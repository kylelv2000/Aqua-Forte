#pragma once

#include <string>
#include <vector>
#include <set>
#include <regex>

namespace aquaforte {

// Result of trigger processing
struct TriggerProcessResult {
    bool success = false;
    std::string new_content;
    std::string error_message;
    int triggers_inserted = 0;
};

// Result of equivalence check
struct EquivalenceCheckResult {
    bool equivalent = false;
    std::string error_message;
    std::string original_constraint;
    std::string modified_constraint;
};

// Trigger processor class
class TriggerProcessor {
public:
    TriggerProcessor();
    
    // Insert triggers into all assert statements in the SMT content
    TriggerProcessResult insert_triggers_to_content(
        const std::string& smt_content,
        const std::vector<std::string>& triggers
    );
    
    // Check the equivalence of a single constraint before and after trigger insertion
    EquivalenceCheckResult check_constraint_equivalence(
        const std::string& original_constraint,
        const std::string& modified_constraint
    );
    
    // Validate the syntax of a trigger
    bool validate_trigger_syntax(const std::string& trigger);
    
    // Extract all assert statements from the SMT content
    std::vector<std::string> extract_assert_statements(const std::string& smt_content);
    
    // Add triggers to a single assert statement
    std::string add_triggers_to_assert(
        const std::string& assert_statement, 
        const std::vector<std::string>& triggers
    );

    // Verify the structural consistency of an expression
    bool verify_expression_structure(const std::string& original, const std::string& modified);
    
    // Check if two expressions have the same quantifier structure
    bool has_same_quantifier_structure(const std::string& original, const std::string& modified);

private:
    std::regex assert_pattern_;
    std::regex trigger_pattern_;
    std::regex quantifier_pattern_;
    
    // Check if a constraint contains quantifiers
    bool contains_quantifiers(const std::string& constraint);
    
    // Format the trigger string
    std::string format_triggers(const std::vector<std::string>& triggers);
    
    // Parse the content of an assert statement
    std::string extract_assert_content(const std::string& assert_statement);
    
    // Check if a trigger is applicable to a given constraint
    bool is_trigger_applicable(const std::string& constraint, const std::string& trigger);
    
    // Normalize a constraint expression (remove whitespace, unify format)
    std::string normalize_expression(const std::string& expr);
    
    // Manually insert triggers into quantifiers (handle complex nested structures)
    std::string insert_triggers_manual(const std::string& text, const std::string& trigger_str);
};

} // namespace aquaforte 
