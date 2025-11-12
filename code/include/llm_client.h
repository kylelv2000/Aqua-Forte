#pragma once

#include <string>
#include <vector>
#include <memory>

namespace aquaforte {

// Forward declaration
struct Config;

struct FunctionInstantiation {
    std::string function_name;
    std::vector<std::string> parameters;
    std::string return_type;
    std::string definition;
    double confidence = 0.8;
};

// LLM response structure, including function definitions and global triggers
struct LLMResponse {
    bool success = false;
    std::string chain_of_thought;
    std::vector<FunctionInstantiation> functions;
    std::vector<std::string> triggers;  // Global list of triggers
};

class LLMClient {
public:
    explicit LLMClient(const Config& config);
    
    // Generate function instantiation JSON file
    bool generate_functions_json(
        const std::string& smt_content,
        const std::vector<struct UninterpretedFunction>& functions,
        const std::string& output_file
    );
    
    // Read function definitions from JSON file
    static std::vector<FunctionInstantiation> read_functions_from_json(
        const std::string& json_file
    );
    
    // Read the full LLM response from a JSON file (including functions and triggers)
    static LLMResponse read_llm_response_from_json(
        const std::string& json_file
    );

private:
    // LLM configuration parameters
    std::string api_key_;
    std::string api_base_;
    std::string model_;
    double temperature_;
    int max_tokens_;
    double timeout_;
    int max_retries_;
    bool enable_streaming_;
    std::string organization_id_;
    std::string system_prompt_;
    std::string function_prompt_;
    std::string optimization_prompt_;
    
    std::string build_prompt(
        const std::string& smt_content,
        const std::vector<struct UninterpretedFunction>& functions
    );
    
    std::string call_openai_api(const std::string& prompt);
};

} // namespace aquaforte 
