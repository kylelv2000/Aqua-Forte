#include "special_point_constraint.h"
#include <iostream>
#include <sstream>
#include <regex>
#include <algorithm>
#include <cmath>

namespace aquaforte {

SpecialPointConstraintGenerator::SpecialPointConstraintGenerator() {
}

bool SpecialPointConstraintGenerator::is_suitable_for_special_point_constraints(
    const std::vector<InstantiatedFunction>& instantiated_functions) {
    
    // Check if there are suitable single-parameter numerical functions, and no more than 3
    std::vector<InstantiatedFunction> suitable_functions;
    
    for (const auto& func : instantiated_functions) {
        if (is_single_numeric_parameter_function(func)) {
            suitable_functions.push_back(func);
        }
    }
    
    // Supports at most 3 single-parameter numerical functions
    return suitable_functions.size() > 0 && suitable_functions.size() <= 3;
}

bool SpecialPointConstraintGenerator::is_single_numeric_parameter_function(
    const InstantiatedFunction& func) {
    
    // Check if it is a single-parameter function and the parameter type is numeric (Int, Integer, Real, etc.)
    return func.param_types.size() == 1 && 
           (func.param_types[0] == "Int" || 
            func.param_types[0] == "Integer" || 
            func.param_types[0] == "Real" ||
            func.param_types[0] == "real" ||
            func.param_types[0] == "Number");
}

SpecialPointConstraintResult SpecialPointConstraintGenerator::generate_special_point_constraints(
    const std::string& original_content,
    const std::vector<InstantiatedFunction>& instantiated_functions) {
    
    SpecialPointConstraintResult result;
    
    // Filter out suitable single-parameter numerical functions
    std::vector<InstantiatedFunction> suitable_functions;
    for (const auto& func : instantiated_functions) {
        if (is_single_numeric_parameter_function(func)) {
            suitable_functions.push_back(func);
        }
    }
    
    if (suitable_functions.empty()) {
        result.error_message = "No suitable single-parameter numerical functions found";
        return result;
    }
    
    if (suitable_functions.size() > 3) {
        result.error_message = "Number of single-parameter numerical functions exceeds 3, not suitable for special point constraints";
        return result;
    }
    
    try {
        if (suitable_functions.size() == 1) {
            // Single function: generate 8 combinations of 0, 1, -1 (based on negation constraint)
            result.sub_problems = generate_single_function_constraints_with_negation(
                original_content, suitable_functions[0], instantiated_functions);
            result.constraint_count = 8;
        } else {
            // Multiple functions: generate 2^k combinations of 0 (based on negation constraint)
            result.sub_problems = generate_multi_function_constraints_with_negation(
                original_content, suitable_functions, instantiated_functions);
            result.constraint_count = static_cast<int>(std::pow(2, suitable_functions.size()));
        }
        
        result.success = true;
        
    } catch (const std::exception& e) {
        result.success = false;
        result.error_message = "Error generating special point constraints: " + std::string(e.what());
    }
    
    return result;
}

std::string SpecialPointConstraintGenerator::generate_point_constraint(
    const InstantiatedFunction& func,
    const std::string& value,
    bool is_equal) {
    
    // Generate constraint: f(value) == body[param->value] or f(value) != body[param->value]
    std::string constraint = "(";
    constraint += is_equal ? "= " : "not (= ";
    
    // Function call part: f(value)
    constraint += "(" + func.name + " " + value + ")";
    
    // Instantiated function body: replace the parameter with the specific value
    std::string instantiated_body = func.body;
    if (!func.param_names.empty()) {
        std::string param_name = func.param_names[0];  // single-parameter function
        std::regex param_regex("\\b" + param_name + "\\b");
        instantiated_body = std::regex_replace(instantiated_body, param_regex, value);
    }
    
    constraint += " " + instantiated_body;
    
    if (!is_equal) {
        constraint += ")";  // close the parenthesis of not
    }
    constraint += ")";
    
    return constraint;
}

std::string SpecialPointConstraintGenerator::add_constraint_to_content(
    const std::string& original_content,
    const std::string& constraint) {
    
    if (constraint.empty()) {
        return original_content;
    }
    
    std::istringstream stream(original_content);
    std::stringstream new_content;
    std::string line;
    bool added_constraint = false;
    
    while (std::getline(stream, line)) {
        // Insert constraint after the last assert and before check-sat
        if (!added_constraint && line.find("(check-sat)") != std::string::npos) {
            // Insert constraint before check-sat
            new_content << "(assert " << constraint << ")\n";
            added_constraint = true;
        }
        new_content << line << "\n";
    }
    
    // If check-sat is not found, add at the end of the file
    if (!added_constraint) {
        new_content << "(assert " << constraint << ")\n";
    }
    
    return new_content.str();
}

std::vector<std::vector<bool>> SpecialPointConstraintGenerator::generate_binary_combinations(int count) {
    std::vector<std::vector<bool>> combinations;
    int total_combinations = static_cast<int>(std::pow(2, count));
    
    for (int i = 0; i < total_combinations; ++i) {
        std::vector<bool> combination;
        for (int j = 0; j < count; ++j) {
            combination.push_back((i >> j) & 1);
        }
        combinations.push_back(combination);
    }
    
    return combinations;
}

std::string SpecialPointConstraintGenerator::generate_negation_constraint_for_all_functions(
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

std::vector<std::string> SpecialPointConstraintGenerator::generate_single_function_constraints_with_negation(
    const std::string& original_content,
    const InstantiatedFunction& func,
    const std::vector<InstantiatedFunction>& all_instantiated_functions) {
    
    std::vector<std::string> sub_problems;
    
    // Select special point values based on parameter type
    std::vector<std::string> values;
    if (func.param_types[0] == "Real" || func.param_types[0] == "real") {
        values = {"0.0", "1.0", "-1.0"};
    } else {
        values = {"0", "1", "-1"};
    }
    
    // First, generate the base negation constraint
    std::string base_negation_constraint = generate_negation_constraint_for_all_functions(all_instantiated_functions);
    
    // Generate 2^3 = 8 combinations: each special point has two cases, equal or not equal
    // Use binary representation: 0 for equal, 1 for not equal
    for (int i = 0; i < 8; ++i) {
        std::vector<std::string> constraints;
        
        // Add base negation constraint
        if (!base_negation_constraint.empty()) {
            constraints.push_back(base_negation_constraint);
        }
        
        // Add special point constraints
        for (int j = 0; j < 3; ++j) {
            bool is_equal = ((i >> j) & 1) == 0;  // bit 0 means equal, bit 1 means not equal
            std::string constraint = generate_point_constraint(func, values[j], is_equal);
            constraints.push_back(constraint);
        }
        
        // Combine all constraints
        std::string combined_constraint;
        if (constraints.size() == 1) {
            combined_constraint = constraints[0];
        } else {
            combined_constraint = "(and";
            for (const auto& constraint : constraints) {
                combined_constraint += " " + constraint;
            }
            combined_constraint += ")";
        }
        
        std::string problem = add_constraint_to_content(original_content, combined_constraint);
        sub_problems.push_back(problem);
    }
    
    return sub_problems;
}

std::vector<std::string> SpecialPointConstraintGenerator::generate_multi_function_constraints_with_negation(
    const std::string& original_content,
    const std::vector<InstantiatedFunction>& functions,
    const std::vector<InstantiatedFunction>& all_instantiated_functions) {
    
    std::vector<std::string> sub_problems;
    
    // First, generate the base negation constraint
    std::string base_negation_constraint = generate_negation_constraint_for_all_functions(all_instantiated_functions);
    
    // Generate 2^k combinations, where each function at point 0 is either equal to its definition or not
    auto combinations = generate_binary_combinations(static_cast<int>(functions.size()));
    
    for (const auto& combination : combinations) {
        std::vector<std::string> constraints;
        
        // Add base negation constraint
        if (!base_negation_constraint.empty()) {
            constraints.push_back(base_negation_constraint);
        }
        
        // Add special point constraints
        for (size_t i = 0; i < functions.size(); ++i) {
            // Choose the representation of 0 based on the parameter type
            std::string zero_value = (functions[i].param_types[0] == "Real" || functions[i].param_types[0] == "real") ? "0.0" : "0";
            std::string constraint = generate_point_constraint(
                functions[i], zero_value, combination[i]);
            constraints.push_back(constraint);
        }
        
        // Combine all constraints
        std::string combined_constraint;
        if (constraints.size() == 1) {
            combined_constraint = constraints[0];
        } else {
            combined_constraint = "(and";
            for (const auto& constraint : constraints) {
                combined_constraint += " " + constraint;
            }
            combined_constraint += ")";
        }
        
        std::string problem = add_constraint_to_content(original_content, combined_constraint);
        sub_problems.push_back(problem);
    }
    
    return sub_problems;
}

} // namespace aquaforte 
