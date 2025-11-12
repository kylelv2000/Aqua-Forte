#pragma once

#include <string>
#include <vector>
#include <optional>
#include <regex>
#include <set>

namespace aquaforte {

struct UninterpretedFunction {
    std::string name;
    std::vector<std::string> parameters;
    std::string return_type;
    std::vector<std::string> usage_contexts;
};

struct SMTParseResult {
    bool success = false;
    std::optional<std::string> logic;
    std::vector<UninterpretedFunction> uninterpreted_functions;
    std::set<std::string> custom_types;  // Custom types declared with declare-sort
    std::string content;
    std::string error_message;
};

// Instantiated function information structure
struct InstantiatedFunction {
    std::string name;
    std::vector<std::string> param_names;
    std::vector<std::string> param_types;
    std::string return_type;
    std::string body;
    std::string full_definition;  // Complete define-fun definition
};

class SMTParser {
public:
    SMTParser();
    
    SMTParseResult parse_file(const std::string& file_path);
    SMTParseResult parse_content(const std::string& content);
    
    // Replace function definitions
    struct ReplaceResult {
        bool success;
        std::string new_content;
        std::string error_message;
        std::vector<InstantiatedFunction> instantiated_functions;  // New: instantiated function info
    };
    
    ReplaceResult replace_function_definitions(
        const std::string& original_content,
        const std::vector<std::pair<std::string, std::string>>& function_definitions
    );
    
    // Generate negation constraint: based on instantiated function information
    std::string generate_negation_constraint(
        const std::vector<InstantiatedFunction>& instantiated_functions
    );
    
    // Add negation constraint to SMT content
    std::string add_negation_constraint_to_content(
        const std::string& original_content,
        const std::string& negation_constraint
    );
    
private:
    std::regex logic_pattern_;
    std::regex declare_fun_pattern_;
    std::regex define_fun_pattern_;
    std::regex define_fun_rec_pattern_;  // New: recursive function definition pattern
    std::regex declare_sort_pattern_;
    
    std::vector<std::string> find_usage_contexts(
        const std::string& func_name, 
        const std::string& content
    );
    
    // Remove comment lines from SMT content
    std::string remove_comments(const std::string& content);
    
    // Functions related to precise function signature matching
    std::string extract_function_signature(const std::string& define_fun_str);
    
    std::string build_signature(
        const std::string& func_name,
        const std::string& params_str, 
        const std::string& return_type
    );

    // Parse detailed information of define-fun
    InstantiatedFunction parse_define_fun_details(const std::string& define_fun_str);
    
    std::vector<std::string> parse_parameter_types(const std::string& params_str);
    
    std::vector<std::string> extract_parameter_types_simple(const std::string& params_content);
};

} // namespace aquaforte 
