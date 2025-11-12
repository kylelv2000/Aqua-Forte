#include "smt_parser.h"
#include <fstream>
#include <sstream>
#include <set>
#include <map>
#include <algorithm>

namespace aquaforte {

SMTParser::SMTParser() 
    : logic_pattern_(R"(\(set-logic\s+(\w+)\))"),
      declare_fun_pattern_(R"(\(declare-fun\s+(\w+)\s*\((.*?)\)\s*(\w+)\))"),
      define_fun_pattern_(R"(\(define-fun\s+(\w+)\s*\((.*?)\)\s*(\w+)\s+(.*)\))"),
      define_fun_rec_pattern_(R"(\(define-fun-rec\s+(\w+)\s*\((.*?)\)\s*(\w+)\s+(.*)\))"),
      declare_sort_pattern_(R"(\(declare-sort\s+(\w+)\s+(\d+)\))") {
}

// Remove comment lines from SMT content
std::string SMTParser::remove_comments(const std::string& content) {
    std::istringstream stream(content);
    std::stringstream result;
    std::string line;
    
    while (std::getline(stream, line)) {
        // Check if it is a comment line (starts with a semicolon, ignoring leading whitespace)
        std::string trimmed_line = line;
        trimmed_line.erase(0, trimmed_line.find_first_not_of(" \t"));
        
        // If it is not a comment line and not empty, keep it
        if (!trimmed_line.empty() && trimmed_line[0] != ';') {
            result << line << "\n";
        }
    }
    
    return result.str();
}

SMTParseResult SMTParser::parse_file(const std::string& file_path) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        SMTParseResult result;
        result.success = false;
        result.error_message = "Could not open file: " + file_path;
        return result;
    }
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    return parse_content(buffer.str());
}

SMTParseResult SMTParser::parse_content(const std::string& content) {
    SMTParseResult result;
    result.content = remove_comments(content);  // Use content with comments removed
    
    try {
        // Parse logic
        std::smatch match;
        if (std::regex_search(result.content, match, logic_pattern_)) {
            result.logic = match[1].str();
        }
        
        // Collect custom type information (declare-sort)
        std::set<std::string> custom_types;
        auto sort_begin = std::sregex_iterator(result.content.begin(), result.content.end(), declare_sort_pattern_);
        auto sort_end = std::sregex_iterator();
        
        for (auto it = sort_begin; it != sort_end; ++it) {
            const std::smatch& match = *it;
            std::string sort_name = match[1].str();
            custom_types.insert(sort_name);
        }
        
        // Find declared and defined functions - using precise signature matching
        std::set<std::string> declared_signatures;
        std::set<std::string> defined_signatures;
        
        // Find all declare-fun
        auto declare_begin = std::sregex_iterator(result.content.begin(), result.content.end(), declare_fun_pattern_);
        auto declare_end = std::sregex_iterator();
        
        for (auto it = declare_begin; it != declare_end; ++it) {
            const std::smatch& match = *it;
            std::string func_name = match[1].str();
            std::string params_str = match[2].str();
            std::string return_type = match[3].str();
            
            // Use unified parameter parsing logic
            auto param_types = parse_parameter_types(params_str);
            
            // Build precise signature
            std::string signature = build_signature(func_name, params_str, return_type);
            declared_signatures.insert(signature);
            
            // Find usage contexts
            auto usage_contexts = find_usage_contexts(func_name, result.content);
            
            UninterpretedFunction func;
            func.name = func_name;
            func.parameters = param_types;  // Use the parsed list of types
            func.return_type = return_type;
            func.usage_contexts = usage_contexts;
            
            result.uninterpreted_functions.push_back(func);
        }
        
        // Find all define-fun and define-fun-rec and extract their full signatures
        std::istringstream content_stream(result.content);
        std::string line;
        while (std::getline(content_stream, line)) {
            // Support define-fun and define-fun-rec
            if (line.find("(define-fun") != std::string::npos || line.find("define-fun-rec") != std::string::npos) {
                // May span multiple lines, collect the full definition
                std::string full_define = line;
                int paren_count = 0;
                for (char c : line) {
                    if (c == '(') paren_count++;
                    else if (c == ')') paren_count--;
                }
                
                // If parentheses do not match, continue reading subsequent lines
                while (paren_count > 0 && std::getline(content_stream, line)) {
                    full_define += "\n" + line;
                    for (char c : line) {
                        if (c == '(') paren_count++;
                        else if (c == ')') paren_count--;
                    }
                }
                
                // Extract the signature of define-fun or define-fun-rec
                std::string define_signature = extract_function_signature(full_define);
                if (!define_signature.empty()) {
                    defined_signatures.insert(define_signature);
                }
            }
        }
        
        // Filter out defined functions based on precise signatures
        result.uninterpreted_functions.erase(
            std::remove_if(result.uninterpreted_functions.begin(), 
                          result.uninterpreted_functions.end(),
                          [&defined_signatures, this](const UninterpretedFunction& func) {
                              // Reconstruct the signature of this function for comparison
                              std::string func_signature = func.name + "|";
                              for (size_t i = 0; i < func.parameters.size(); i++) {
                                  if (i > 0) func_signature += ",";
                                  func_signature += func.parameters[i];
                              }
                              func_signature += "|" + func.return_type;
                              return defined_signatures.count(func_signature) > 0;
                          }),
            result.uninterpreted_functions.end()
        );
        
        result.custom_types = custom_types;
        result.success = true;
        
    } catch (const std::exception& e) {
        result.success = false;
        result.error_message = "Parsing failed: " + std::string(e.what());
    }
    
    return result;
}

std::vector<std::string> SMTParser::find_usage_contexts(
    const std::string& func_name, 
    const std::string& content) {
    
    std::vector<std::string> contexts;
    std::istringstream stream(content);
    std::string line;
    
    std::regex declare_regex(R"(\(declare-fun\s+)" + func_name + R"(\s)");
    
    while (std::getline(stream, line)) {
        // Skip comment lines
        if (line.empty() || line[0] == ';') continue;
        
        // If it contains the function name but is not a declare line
        if (line.find(func_name) != std::string::npos && 
            !std::regex_search(line, declare_regex)) {
            // Remove leading/trailing whitespace
            line.erase(0, line.find_first_not_of(" \t"));
            line.erase(line.find_last_not_of(" \t") + 1);
            
            contexts.push_back(line);
            if (contexts.size() >= 3) break;  // Limit the number of contexts
        }
    }
    
    return contexts;
}

SMTParser::ReplaceResult SMTParser::replace_function_definitions(
    const std::string& original_content,
    const std::vector<std::pair<std::string, std::string>>& function_definitions) {
    
    ReplaceResult result;
    
    try {
        std::istringstream stream(original_content);
        std::stringstream new_content;
        std::string line;
        std::set<std::string> replaced_functions;
        
        // Parse all provided define-fun or define-fun-rec, create a map from signature to definition
        std::map<std::string, std::string> signature_to_definition;
        std::map<std::string, InstantiatedFunction> signature_to_instantiated;
        
        for (const auto& pair : function_definitions) {
            std::string func_name = pair.first;
            std::string define_fun_str = pair.second;
            
            // Extract the full signature from define-fun or define-fun-rec
            std::string signature = extract_function_signature(define_fun_str);
            if (!signature.empty()) {
                signature_to_definition[signature] = define_fun_str;
                
                // Parse define-fun to extract detailed information
                InstantiatedFunction inst_func = parse_define_fun_details(define_fun_str);
                if (!inst_func.name.empty()) {
                    signature_to_instantiated[signature] = inst_func;
                }
            }
        }
        
        while (std::getline(stream, line)) {
            std::smatch match;
            if (std::regex_search(line, match, declare_fun_pattern_)) {
                std::string func_name = match[1].str();
                std::string declare_params = match[2].str();
                std::string declare_return_type = match[3].str();
                
                // Construct the full signature of declare-fun
                std::string declare_signature = build_signature(func_name, declare_params, declare_return_type);
                
                // Precise match: find the corresponding definition based on the full signature
                auto it = signature_to_definition.find(declare_signature);
                if (it != signature_to_definition.end()) {
                    new_content << it->second << "\n";
                    replaced_functions.insert(declare_signature);
                    
                    // Record the information of the instantiated function
                    auto inst_it = signature_to_instantiated.find(declare_signature);
                    if (inst_it != signature_to_instantiated.end()) {
                        result.instantiated_functions.push_back(inst_it->second);
                    }
                } else {
                    new_content << line << "\n";
                }
            } else {
                new_content << line << "\n";
            }
        }
        
        result.success = true;
        result.new_content = new_content.str();
        
    } catch (const std::exception& e) {
        result.success = false;
        result.error_message = "Function definition replacement failed: " + std::string(e.what());
        result.new_content = original_content;
    }
    
    return result;
}

// Extract function signature from a define-fun or define-fun-rec string
std::string SMTParser::extract_function_signature(const std::string& define_fun_str) {
    // Parser that supports both define-fun and define-fun-rec
    
    // First check if it's define-fun or define-fun-rec
    bool is_recursive = (define_fun_str.find("(define-fun-rec") != std::string::npos);
    bool is_normal = (define_fun_str.find("(define-fun") != std::string::npos && !is_recursive);
    
    if (!is_recursive && !is_normal) return "";
    
    std::istringstream stream(define_fun_str);
    std::string token;
    
    // Skip '('
    if (!(stream >> token)) return "";
    if (token != "(define-fun" && token != "(define-fun-rec") {
        // Might start with a standalone '(', read the next token
        if (token == "(") {
            if (!(stream >> token)) return "";
            if (token != "define-fun" && token != "define-fun-rec") return "";
        } else {
            return "";
        }
    }
    
    // Read function name
    std::string func_name;
    if (!(stream >> func_name)) return "";
    
    // Read parameter list - find the complete block of parentheses
    std::string params_block;
    if (!(stream >> token) || token[0] != '(') return "";
    
    // Collect the full parameter block from the current position
    std::string remaining_content;
    std::getline(stream, remaining_content);
    std::string full_remaining = token + remaining_content;
    
    // Manually parse the parameter block (parenthesis matching)
    size_t pos = 0;
    int paren_count = 0;
    size_t param_start = 0;
    
    for (size_t i = 0; i < full_remaining.length(); i++) {
        if (full_remaining[i] == '(') {
            if (paren_count == 0) param_start = i;
            paren_count++;
        } else if (full_remaining[i] == ')') {
            paren_count--;
            if (paren_count == 0) {
                params_block = full_remaining.substr(param_start, i - param_start + 1);
                pos = i + 1;
                break;
            }
        }
    }
    
    if (params_block.empty()) return "";
    
    // Extract return type (the next token after the parameter block)
    std::string return_type;
    std::istringstream remaining_stream(full_remaining.substr(pos));
    if (!(remaining_stream >> return_type)) return "";
    
    // Parse type information within the parameter block
    std::string params_content = params_block.substr(1, params_block.length() - 2); // remove outer parentheses
    auto param_types = extract_parameter_types_simple(params_content);
    
    // Build signature
    std::string signature = func_name + "|";
    for (size_t i = 0; i < param_types.size(); i++) {
        if (i > 0) signature += ",";
        signature += param_types[i];
    }
    signature += "|" + return_type;
    
    return signature;
}

// Simple parameter type extractor
std::vector<std::string> SMTParser::extract_parameter_types_simple(const std::string& params_content) {
    std::vector<std::string> types;
    
    if (params_content.empty()) return types;
    
    // If there are no inner parentheses, it's declare-fun format: just a list of types
    if (params_content.find('(') == std::string::npos) {
        std::istringstream stream(params_content);
        std::string type;
        while (stream >> type) {
            types.push_back(type);
        }
        return types;
    }
    
    // define-fun format: parse (param1 Type1) (param2 Type2) ...
    size_t pos = 0;
    while (pos < params_content.length()) {
        // Skip whitespace
        while (pos < params_content.length() && std::isspace(params_content[pos])) pos++;
        if (pos >= params_content.length()) break;
        
        // Find the start of a parameter definition
        if (params_content[pos] != '(') break;
        
        // Find the corresponding closing parenthesis
        size_t start = pos + 1;
        int paren_count = 1;
        pos++;
        
        while (pos < params_content.length() && paren_count > 0) {
            if (params_content[pos] == '(') paren_count++;
            else if (params_content[pos] == ')') paren_count--;
            pos++;
        }
        
        if (paren_count == 0) {
            // Extract parameter definition
            std::string param_def = params_content.substr(start, pos - start - 1);
            
            // Extract type (the last token)
            std::istringstream param_stream(param_def);
            std::string token, type;
            while (param_stream >> token) {
                type = token; // Keep the last token as the type
            }
            
            if (!type.empty()) {
                types.push_back(type);
            }
        }
    }
    
    return types;
}

// Build a normalized function signature: name|param1,param2,...|return_type
std::string SMTParser::build_signature(
    const std::string& func_name,
    const std::string& params_str, 
    const std::string& return_type) {
    
    auto param_types = parse_parameter_types(params_str);
    
    std::string signature = func_name + "|";
    for (size_t i = 0; i < param_types.size(); ++i) {
        if (i > 0) signature += ",";
        signature += param_types[i];
    }
    signature += "|" + return_type;
    
    return signature;
}

// Improved parameter type parsing function
std::vector<std::string> SMTParser::parse_parameter_types(const std::string& params_str) {
    std::vector<std::string> types;
    
    if (params_str.empty()) {
        return types; // function with no parameters
    }
    
    // Remove leading/trailing whitespace
    std::string clean_params = params_str;
    clean_params.erase(0, clean_params.find_first_not_of(" \t"));
    clean_params.erase(clean_params.find_last_not_of(" \t") + 1);
    
    if (clean_params.empty()) return types;
    
    // Check if it's define-fun format: ((x Int) (y Bool)) or ((x Int))
    // The parameter format for define-fun includes variable names and types, e.g., ((x Int)) or ((x Int) (y Bool))
    bool is_define_fun_format = false;
    if (clean_params.front() == '(' && clean_params.back() == ')') {
        // Check after removing the outermost parentheses
        std::string inner = clean_params.substr(1, clean_params.length() - 2);
        // If there are still parenthesis structures inside, it's define-fun format
        is_define_fun_format = (inner.find('(') != std::string::npos && inner.find(')') != std::string::npos);
    }
    
    if (is_define_fun_format) {
        
        // define-fun format: parse ((param1 Type1) (param2 Type2) ...)
        size_t pos = 0;
        
        // If it starts with ((, skip the first (
        if (clean_params.substr(0, 2) == "((") {
            pos = 1;
        }
        
        while (pos < clean_params.length()) {
            // Find the start of the next parameter definition
            size_t start = clean_params.find('(', pos);
            if (start == std::string::npos) break;
            
            // Find the corresponding closing parenthesis
            int paren_count = 1;
            size_t end = start + 1;
            while (end < clean_params.length() && paren_count > 0) {
                if (clean_params[end] == '(') paren_count++;
                else if (clean_params[end] == ')') paren_count--;
                end++;
            }
            
            if (paren_count == 0) {
                // Extract parameter definition
                std::string param_def = clean_params.substr(start + 1, end - start - 2);
                
                // Parse parameter name and type
                std::istringstream param_stream(param_def);
                std::string param_name, param_type;
                param_stream >> param_name >> param_type;
                
                if (!param_type.empty()) {
                    types.push_back(param_type);
                }
            }
            
            pos = end;
        }
    } else {
        // declare-fun format: just a list of types (Int Bool Real) or Int Bool Real
        
        // Remove outer parentheses (if any)
        if (clean_params.front() == '(' && clean_params.back() == ')') {
            clean_params = clean_params.substr(1, clean_params.length() - 2);
        }
        
        std::istringstream stream(clean_params);
        std::string token;
        
        while (stream >> token) {
            // Ensure the token does not contain parentheses
            token.erase(std::remove(token.begin(), token.end(), '('), token.end());
            token.erase(std::remove(token.begin(), token.end(), ')'), token.end());
            
            if (!token.empty()) {
                types.push_back(token);
            }
        }
    }
    
    return types;
}

// Parse detailed information of define-fun
InstantiatedFunction SMTParser::parse_define_fun_details(const std::string& define_fun_str) {
    InstantiatedFunction result;
    
    // Parser that supports both define-fun and define-fun-rec
    std::regex define_pattern(R"(\(define-fun(?:-rec)?\s+(\w+)\s*\((.*?)\)\s*(\w+)\s+(.*)\))");
    std::smatch match;
    
    if (!std::regex_search(define_fun_str, match, define_pattern)) {
        return result; // Return an empty result
    }
    
    result.name = match[1].str();
    std::string params_str = match[2].str();
    result.return_type = match[3].str();
    result.body = match[4].str();
    result.full_definition = define_fun_str;
    
    // Parse parameters
    if (!params_str.empty()) {
        // Parse parameters like "(x Int) (y Bool)"
        std::regex param_pattern(R"(\(\s*(\w+)\s+(\w+)\s*\))");
        auto param_begin = std::sregex_iterator(params_str.begin(), params_str.end(), param_pattern);
        auto param_end = std::sregex_iterator();
        
        for (auto it = param_begin; it != param_end; ++it) {
            result.param_names.push_back((*it)[1].str());
            result.param_types.push_back((*it)[2].str());
        }
    }
    
    return result;
}

// Generate negation constraint: based on instantiated function information
std::string SMTParser::generate_negation_constraint(
    const std::vector<InstantiatedFunction>& instantiated_functions) {
    
    if (instantiated_functions.empty()) {
        return "";
    }
    
    std::vector<std::string> individual_constraints;
    
    for (const auto& inst_func : instantiated_functions) {
        // Generate new variable names (to avoid naming conflicts)
        std::string constraint = "(exists (";
        for (size_t i = 0; i < inst_func.param_names.size(); ++i) {
            if (i > 0) constraint += " ";
            constraint += "(" + inst_func.param_names[i] + "_neg " + inst_func.param_types[i] + ")";
        }
        constraint += ") ";
        
        // Generate constraint: f(params) != body[params replaced with new variables]
        constraint += "(not (= ";
        
        // Original function call
        constraint += "(" + inst_func.name;
        for (const auto& param_name : inst_func.param_names) {
            constraint += " " + param_name + "_neg";
        }
        constraint += ")";
        
        // Instantiated function body (parameters need to be replaced with new variables)
        std::string instantiated_body = inst_func.body;
        for (size_t i = 0; i < inst_func.param_names.size(); ++i) {
            std::regex param_regex("\\b" + inst_func.param_names[i] + "\\b");
            instantiated_body = std::regex_replace(instantiated_body, param_regex, inst_func.param_names[i] + "_neg");
        }
        constraint += " " + instantiated_body;
        
        constraint += ")))";
        
        individual_constraints.push_back(constraint);
    }
    
    if (individual_constraints.empty()) {
        return "";
    }
    
    // Connect all constraints with OR
    if (individual_constraints.size() == 1) {
        return individual_constraints[0];
    } else {
        std::string result = "(or";
        for (const auto& constraint : individual_constraints) {
            result += " " + constraint;
        }
        result += ")";
        return result;
    }
}

// Add negation constraint to SMT content
std::string SMTParser::add_negation_constraint_to_content(
    const std::string& original_content,
    const std::string& negation_constraint) {
    
    if (negation_constraint.empty()) {
        return original_content;
    }
    
    std::istringstream stream(original_content);
    std::stringstream new_content;
    std::string line;
    bool added_constraint = false;
    
    while (std::getline(stream, line)) {
        // Insert the negation constraint after the last assert and before check-sat
        if (!added_constraint && line.find("(check-sat)") != std::string::npos) {
            // Insert negation constraint before check-sat
            new_content << "(assert " << negation_constraint << ")\n";
            added_constraint = true;
        }
        new_content << line << "\n";
    }
    
    // If check-sat was not found, add at the end of the file
    if (!added_constraint) {
        new_content << "(assert " << negation_constraint << ")\n";
    }
    
    return new_content.str();
}

} // namespace aquaforte 
