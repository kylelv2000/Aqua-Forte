#pragma once

#include "smt_parser.h"
#include <string>
#include <vector>

namespace aquaforte {

// Special point constraint result
struct SpecialPointConstraintResult {
    bool success = false;
    std::vector<std::string> sub_problems;  // Generated sub-problems
    std::string error_message;
    int constraint_count = 0;  // Number of generated constraints
};

// Special point constraint generator
class SpecialPointConstraintGenerator {
public:
    SpecialPointConstraintGenerator();
    
    // Check if it is suitable to use special point constraints
    // Condition: at most 3 single-parameter numerical uninterpreted functions
    bool is_suitable_for_special_point_constraints(
        const std::vector<InstantiatedFunction>& instantiated_functions
    );
    
    // Generate special point constraints
    // For 1 single-parameter numerical function: assign 0, 1, -1, generating 8 sub-problems (equal/not equal to each value)
    // For k (k<=3) single-parameter numerical functions: assign 0, generating 2^k sub-problems
    SpecialPointConstraintResult generate_special_point_constraints(
        const std::string& original_content,
        const std::vector<InstantiatedFunction>& instantiated_functions
    );

private:
    // Check if the function has a single parameter of a numeric type (Int, Real, etc.)
    bool is_single_numeric_parameter_function(const InstantiatedFunction& func);
    
    // Generate special point constraints (0, 1, -1) for a single function - based on negation constraint
    std::vector<std::string> generate_single_function_constraints_with_negation(
        const std::string& original_content,
        const InstantiatedFunction& func,
        const std::vector<InstantiatedFunction>& all_instantiated_functions
    );
    
    // Generate all combinations of 0-point constraints for multiple functions - based on negation constraint
    std::vector<std::string> generate_multi_function_constraints_with_negation(
        const std::string& original_content,
        const std::vector<InstantiatedFunction>& functions,
        const std::vector<InstantiatedFunction>& all_instantiated_functions
    );
    
    // Generate a single constraint: func_name(value) == body[param->value] or !=
    std::string generate_point_constraint(
        const InstantiatedFunction& func,
        const std::string& value,
        bool is_equal
    );
    
    // Add a constraint to the SMT content
    std::string add_constraint_to_content(
        const std::string& original_content,
        const std::string& constraint
    );
    
    // Generate binary combinations (for multi-function cases)
    std::vector<std::vector<bool>> generate_binary_combinations(int count);
    
    // Generate negation constraint (based on SMTParser functionality)
    std::string generate_negation_constraint_for_all_functions(
        const std::vector<InstantiatedFunction>& instantiated_functions
    );
};

} // namespace aquaforte 
