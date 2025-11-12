#include "llm_client.h"
#include "smt_parser.h"
#include "config.h"
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <iostream>

using json = nlohmann::json;

namespace aquaforte {

// curl callback function
size_t WriteCallback(void* contents, size_t size, size_t nmemb, std::string* userp) {
    userp->append((char*)contents, size * nmemb);
    return size * nmemb;
}

LLMClient::LLMClient(const Config& config) 
    : api_key_(config.llm.api_key),
      api_base_(config.llm.api_base),
      model_(config.llm.model),
      temperature_(config.llm.temperature),
      max_tokens_(config.llm.max_tokens),
      timeout_(config.llm.timeout),
      max_retries_(config.llm.max_retries),
      enable_streaming_(config.llm.enable_streaming),
      organization_id_(config.llm.organization_id),
      system_prompt_(config.llm.system_prompt),
      function_prompt_(config.llm.function_prompt),
      optimization_prompt_(config.llm.optimization_prompt) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

bool LLMClient::generate_functions_json(
    const std::string& smt_content,
    const std::vector<UninterpretedFunction>& functions,
    const std::string& output_file) {
    
    if (api_key_.empty()) {
        std::cerr << "Error: OpenAI API key not set" << std::endl;
        return false;
    }
    
    std::string prompt = build_prompt(smt_content, functions);
    std::string response;
    
    // Implement retry mechanism
    for (int attempt = 0; attempt < max_retries_; ++attempt) {
        response = call_openai_api(prompt);
        if (!response.empty()) {
            break;
        }
        
        if (attempt < max_retries_ - 1) {
            std::cerr << "LLM API call failed, retrying (" << (attempt + 1) << "/" << max_retries_ << ")..." << std::endl;
        }
    }
    
    if (response.empty()) {
        std::cerr << "LLM API call failed: maximum retry count reached " << max_retries_ << std::endl;
        return false;
    }
    
    // Save response to file
    std::ofstream file(output_file);
    if (!file.is_open()) {
        std::cerr << "Could not create output file: " << output_file << std::endl;
        return false;
    }
    
    file << response;
    file.close();
    
    if (g_config && g_config->log_level >= LogLevel::INFO) {
        std::cout << "LLM response saved to: " << output_file << std::endl;
    }
    return true;
}

std::string LLMClient::build_prompt(
    const std::string& smt_content,
    const std::vector<UninterpretedFunction>& functions) {
    
    std::stringstream prompt;
    
    // Use custom prompt from config, or default if not provided
    if (!function_prompt_.empty()) {
        prompt << function_prompt_ << "\n\n";
    } else {
        prompt << "For the given UFNIRA constraint, please modify the declare-fun by providing a specific instance (without introducing new parameters) to determine the satisfiability of the constraints. Please understand the mathematical meaning of the SMT formula and reason from a mathematical perspective to derive the concrete form of the uninterpreted function.\n\
        At the same time, generate some suitable triggers according to the format standard, and generate them uniformly for all constraints, following the defined format below, so as to guide the solver to solve quickly.\n\n";
    }
    prompt << "SMT constraints:\n```\n" << smt_content << "\n```\n\n";
    prompt << "uninterpreted function:\n";
    
    for (const auto& func : functions) {
        prompt << "- " << func.name << ": [";
        for (size_t i = 0; i < func.parameters.size(); ++i) {
            if (i > 0) prompt << ", ";
            prompt << func.parameters[i];
        }
        prompt << "] -> " << func.return_type << "\n";
    }
    
    prompt << "\n Return the result in JSON format. \n Please output the modified declare-fun definition (or the modified declare-fun-rec definition) in the following format:\n";
    prompt << "{\n";
    prompt << "    \"success\": ...,\n";
    prompt << "    \"chain of thought\": \"...\",\n";
    prompt << "    \"functions\": [\n";
    prompt << "        {\n";
    prompt << "            \"function_name\": \"...\",\n";
    prompt << "            \"parameters\": [\"...\"],\n";
    prompt << "            \"return_type\": \"...\",\n";
    prompt << "            \"definition\": \"(define-fun ...), or (define-fun-rec ...)\",\n";
    prompt << "            \"confidence\": ...\n";
    prompt << "        }\n";
    prompt << "    ],\n";
    prompt << "    \"triggers\": [\"trigger1\", \"trigger2\", ...]\n";
    prompt << "}\n\n";

    prompt << "Tips:\n";
    prompt << "0. Do not introduce new function names.\n";
    prompt << "1. The definition must be in complete SMT-LIB format.\n";
    prompt << "2. The function name and type must be consistent with the original file.\n";
    prompt << "3. The definition should satisfy the constraints in the SMT problem.\n";
    prompt << "4. Clearly distinguish between (define-fun) and (define-fun-rec); ensure each follows the correct syntax rules, and avoid using define-fun-rec whenever possible.\n";
    prompt << "5. For triggers: provide SMT-LIB pattern expressions that can guide the solver's instantiation of quantified formulas. Triggers should be function calls that appear in the constraints and can help the solver efficiently find relevant instantiations. Each trigger should be a valid SMT expression without the :pattern wrapper (e.g., \"f x\", \"g (h x)\").\n";
    prompt << "6. Triggers are optional but recommended for functions that appear in quantified contexts to improve solver performance.\n";
    prompt << "7. If the function is of real type, the integer constant must end with .0.\n";
    if(g_config && g_config->log_level >= LogLevel::DEBUG) {
        std::cout << "prompt: " << prompt.str() << std::endl;
    }
    return prompt.str();
}

std::string LLMClient::call_openai_api(const std::string& prompt) {
    CURL* curl;
    CURLcode res;
    std::string response;
    
    curl = curl_easy_init();
    if (!curl) {
        std::cerr << "curl initialization failed" << std::endl;
        return "";
    }
    
    // Build request JSON, using config parameters
    json request_json = {
        {"model", model_},
        {"messages", {
            {{"role", "system"}, {"content", system_prompt_.empty() ? 
                "You are an expert in SMT theory and capable of providing reasonable instantiations for uninterpreted functions. Please think step by step." : system_prompt_}},
            {{"role", "user"}, {"content", prompt}}
        }},
        {"temperature", temperature_},
        {"max_tokens", max_tokens_}
    };
    
    // Add optional parameters
    if (enable_streaming_) {
        request_json["stream"] = true;
    }
    
    // Force JSON output format
    request_json["response_format"] = {{"type", "json_object"}};
    
    std::string request_body = request_json.dump();
    
    struct curl_slist* headers = nullptr;
    std::string auth_header = "Authorization: Bearer " + api_key_;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, auth_header.c_str());
    
    // Add organization ID header (if configured)
    std::string org_header;
    if (!organization_id_.empty()) {
        org_header = "OpenAI-Organization: " + organization_id_;
        headers = curl_slist_append(headers, org_header.c_str());
    }
    
    // Build the full API URL
    std::string api_url = api_base_;
    if (api_url.back() == '/') {
        api_url.pop_back();  // remove trailing slash
    }
    api_url += "/chat/completions";
    
    curl_easy_setopt(curl, CURLOPT_URL, api_url.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request_body.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, static_cast<long>(timeout_));
    
    // Enable verbose debug info (only in debug mode)
    if (g_config && g_config->log_level >= LogLevel::DEBUG) {
        curl_easy_setopt(curl, CURLOPT_VERBOSE, 1L);
    }
    
    res = curl_easy_perform(curl);
    
    if (res != CURLE_OK) {
        std::cerr << "curl request failed: " << curl_easy_strerror(res) << std::endl;
        response.clear();
    } else {
        // Check HTTP response code
        long response_code;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
        
        if (response_code != 200) {
            std::cerr << "HTTP error: " << response_code << std::endl;
            std::cerr << "Response content: " << response << std::endl;
            response.clear();
        } else {
            // Parse response and extract content
            try {
                json response_json = json::parse(response);
                if (response_json.contains("choices") && !response_json["choices"].empty()) {
                    response = response_json["choices"][0]["message"]["content"];
                } else {
                    std::cerr << "API response format error: missing choices field" << std::endl;
                    std::cerr << "Full response: " << response << std::endl;
                    response.clear();
                }
            } catch (const std::exception& e) {
                std::cerr << "JSON parsing failed: " << e.what() << std::endl;
                std::cerr << "Original response: " << response << std::endl;
                response.clear();
            }
        }
    }
    
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    
    return response;
}

std::vector<FunctionInstantiation> LLMClient::read_functions_from_json(
    const std::string& json_file) {
    
    std::vector<FunctionInstantiation> functions;
    
    std::ifstream file(json_file);
    if (!file.is_open()) {
        std::cerr << "Could not open JSON file: " << json_file << std::endl;
        return functions;
    }
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    
    try {
        json data = json::parse(content);
        
        if (!data.value("success", false)) {
            std::cerr << "JSON marked as failed" << std::endl;
            return functions;
        }
        
        if (data.contains("functions")) {
            for (const auto& func_data : data["functions"]) {
                FunctionInstantiation func;
                func.function_name = func_data.value("function_name", "");
                func.parameters = func_data.value("parameters", std::vector<std::string>());
                func.return_type = func_data.value("return_type", "");
                func.definition = func_data.value("definition", "");
                func.confidence = func_data.value("confidence", 0.5);
                
                functions.push_back(func);
            }
        }
        
    } catch (const std::exception& e) {
        std::cerr << "JSON parsing failed: " << e.what() << std::endl;
    }
    if(g_config && g_config->log_level >= LogLevel::INFO) {
        std::cout << "Read " << functions.size() << " function definitions from JSON" << std::endl;
    }
    return functions;
}

LLMResponse LLMClient::read_llm_response_from_json(
    const std::string& json_file) {
    
    LLMResponse response;
    
    std::ifstream file(json_file);
    if (!file.is_open()) {
        std::cerr << "Could not open JSON file: " << json_file << std::endl;
        return response;
    }
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    
    try {
        json data = json::parse(content);
        
        // response.success = data.value("success", false);
        // response.chain_of_thought = data.value("chain of thought", "");
        
        // if (!response.success) {
        //     std::cerr << "JSON marked as failed" << std::endl;
        //     return response;
        // }
        
        // Read function definitions
        if (data.contains("functions")) {
            for (const auto& func_data : data["functions"]) {
                FunctionInstantiation func;
                func.function_name = func_data.value("function_name", "");
                func.parameters = func_data.value("parameters", std::vector<std::string>());
                func.return_type = func_data.value("return_type", "");
                func.definition = func_data.value("definition", "");
                func.confidence = func_data.value("confidence", 0.5);
                
                response.functions.push_back(func);
            }
        }
        
        // Read global triggers
        if (data.contains("triggers")) {
            response.triggers = data.value("triggers", std::vector<std::string>());
        }
        
    } catch (const std::exception& e) {
        std::cerr << "JSON parsing failed: " << e.what() << std::endl;
    }
    
    if(g_config && g_config->log_level >= LogLevel::INFO) {
        std::cout << "Read " << response.functions.size() << " function definitions and " 
                  << response.triggers.size() << " triggers from JSON" << std::endl;
    }
    
    return response;
}

} // namespace aquaforte 
