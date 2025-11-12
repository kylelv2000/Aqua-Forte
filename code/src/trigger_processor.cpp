#include "trigger_processor.h"
#include "config.h"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <cctype>

namespace aquaforte {

TriggerProcessor::TriggerProcessor() 
    : assert_pattern_(R"(\(assert\s+(.*)\))"),
      trigger_pattern_(R"(\{\s*:pattern\s+\((.*?)\)\s*\})"),
      quantifier_pattern_(R"(\b(forall|exists)\s+\()") {
}

TriggerProcessResult TriggerProcessor::insert_triggers_to_content(
    const std::string& smt_content,
    const std::vector<std::string>& triggers) {
    
    TriggerProcessResult result;
    
    if (triggers.empty()) {
        result.success = true;
        result.new_content = smt_content;
        return result;
    }
    
    // Validate the syntax of all triggers
    for (const auto& trigger : triggers) {
        if (!validate_trigger_syntax(trigger)) {
            result.success = false;
            result.error_message = "Invalid trigger syntax: " + trigger;
            return result;
        }
    }
    
    try {
        std::istringstream stream(smt_content);
        std::stringstream new_content;
        std::string line;
        int triggers_inserted = 0;
        
        while (std::getline(stream, line)) {
            std::smatch match;
            
            // Check if it's an assert statement
            if (std::regex_search(line, match, assert_pattern_)) {
                std::string assert_content = match[1].str();
                
                // Check if it contains quantifiers
                if (contains_quantifiers(assert_content)) {
                    // Filter triggers that are applicable to the current constraint
                    std::vector<std::string> applicable_triggers;
                    for (const auto& trigger : triggers) {
                        if (is_trigger_applicable(assert_content, trigger)) {
                            applicable_triggers.push_back(trigger);
                        }
                    }
                    
                    // Only insert if there are applicable triggers
                    if (!applicable_triggers.empty()) {
                        // Check for equivalence before adding triggers
                        std::string modified_line = add_triggers_to_assert(line, applicable_triggers);
                        
                        // Equivalence check
                        auto equiv_result = check_constraint_equivalence(line, modified_line);
                        if (!equiv_result.equivalent) {
                            if (g_config && g_config->log_level >= LogLevel::WARN) {
                                std::cerr << "Warning: Trigger insertion might change constraint semantics: " 
                                          << equiv_result.error_message << std::endl;
                            }
                            // If equivalence check fails, use the original line
                            new_content << line << "\n";
                        } else {
                            new_content << modified_line << "\n";
                            triggers_inserted++;
                            
                            if (g_config && g_config->log_level >= LogLevel::DEBUG) {
                                std::cout << "Successfully inserted " << applicable_triggers.size() 
                                          << " applicable triggers into the constraint." << std::endl;
                            }
                        }
                    } else {
                        // No applicable triggers, keep it as is
                        new_content << line << "\n";
                        if (g_config && g_config->log_level >= LogLevel::DEBUG) {
                            std::cout << "Skipping constraint: no applicable triggers found." << std::endl;
                        }
                    }
                } else {
                    // Constraints without quantifiers don't need triggers
                    new_content << line << "\n";
                }
            } else {
                // Non-assert statements remain unchanged
                new_content << line << "\n";
            }
        }
        
        result.success = true;
        result.new_content = new_content.str();
        result.triggers_inserted = triggers_inserted;
        
        if (g_config && g_config->log_level >= LogLevel::INFO && triggers_inserted > 0) {
            std::cout << "Successfully inserted triggers into " << triggers_inserted << " constraints." << std::endl;
        }
        
    } catch (const std::exception& e) {
        result.success = false;
        result.error_message = "Error occurred while inserting triggers: " + std::string(e.what());
    }
    
    return result;
}

EquivalenceCheckResult TriggerProcessor::check_constraint_equivalence(
    const std::string& original_constraint,
    const std::string& modified_constraint) {
    
    EquivalenceCheckResult result;
    result.original_constraint = original_constraint;
    result.modified_constraint = modified_constraint;
    
    try {
        // Normalize both expressions
        std::string norm_original = normalize_expression(original_constraint);
        std::string norm_modified = normalize_expression(modified_constraint);
        
        // Basic structure validation: check for parenthesis matching and basic structure
        if (!verify_expression_structure(norm_original, norm_modified)) {
            result.equivalent = false;
            result.error_message = "Expression structures are inconsistent.";
            return result;
        }
        
        // Extract the core content of the original constraint (remove assert wrapper)
        std::string original_core = extract_assert_content(norm_original);
        std::string modified_core = extract_assert_content(norm_modified);
        
        // Check if the modified constraint just adds triggers at the quantifier
        // This is a simplified equivalence check: verifies if the parts other than triggers are the same
        
        // Remove trigger patterns from the modified content
        std::string modified_without_triggers = std::regex_replace(
            modified_core, trigger_pattern_, "");
        
        // Compare after normalization
        std::string norm_original_core = normalize_expression(original_core);
        std::string norm_modified_without_triggers = normalize_expression(modified_without_triggers);
        
        // Check if the core logic is the same
        if (norm_original_core == norm_modified_without_triggers) {
            result.equivalent = true;
        } else {
            // More complex equivalence check: verify if the quantifier structure remains unchanged
            if (has_same_quantifier_structure(original_core, modified_without_triggers)) {
                result.equivalent = true;
            } else {
                result.equivalent = false;
                result.error_message = "Trigger insertion changed the core logic of the constraint.";
            }
        }
        
    } catch (const std::exception& e) {
        result.equivalent = false;
        result.error_message = "Equivalence check failed: " + std::string(e.what());
    }
    
    return result;
}

bool TriggerProcessor::validate_trigger_syntax(const std::string& trigger) {
    if (trigger.empty()) return false;
    
    // Triggers can be in various formats:
    // 1. Simple format: function name + arguments, e.g., "f x" or "g x y"
    // 2. Full S-expression format: e.g., "(f x)" or "(g x y)"
    // 3. Complex expression: e.g., "(f (+ x y))" or "(f (- x y))"
    
    // Check for matching parentheses
    int paren_count = 0;
    bool has_parens = false;
    
    for (char c : trigger) {
        if (c == '(') {
            paren_count++;
            has_parens = true;
        } else if (c == ')') {
            paren_count--;
            if (paren_count < 0) return false;
        }
    }
    
    if (paren_count != 0) return false;
    
    // Check for valid identifiers (function names or operators)
    std::regex identifier_pattern(R"(\b[a-zA-Z_+\-*/=<>!][a-zA-Z0-9_+\-*/=<>!]*\b)");
    if (!std::regex_search(trigger, identifier_pattern)) {
        return false;
    }
    
    // If it has parentheses, validate as a proper S-expression format
    if (has_parens) {
        // A more lenient S-expression validation, supporting nested expressions
        // Basic check: must contain at least one function call-like structure
        std::regex sexp_pattern(R"(\(\s*[a-zA-Z_+\-*/=<>!][a-zA-Z0-9_+\-*/=<>!]*(\s+[^)]*)*\s*\))");
        return std::regex_search(trigger, sexp_pattern);
    } else {
        // Simple format: function name followed by arguments (can include numbers and basic operators)
        std::regex simple_pattern(R"([a-zA-Z_+\-*/=<>!][a-zA-Z0-9_+\-*/=<>!]*(\s+[a-zA-Z0-9_+\-*/=<>!]+)*)");
        return std::regex_match(trigger, simple_pattern);
    }
}

std::vector<std::string> TriggerProcessor::extract_assert_statements(const std::string& smt_content) {
    std::vector<std::string> assert_statements;
    std::istringstream stream(smt_content);
    std::string line;
    
    while (std::getline(stream, line)) {
        std::smatch match;
        if (std::regex_search(line, match, assert_pattern_)) {
            assert_statements.push_back(line);
        }
    }
    
    return assert_statements;
}

std::string TriggerProcessor::add_triggers_to_assert(
    const std::string& assert_statement, 
    const std::vector<std::string>& triggers) {
    
    if (triggers.empty()) return assert_statement;
    
    // SMT-LIB trigger syntax: (forall ((var Type)) (! formula :pattern ((pattern1) (pattern2))))
    // We need to find the formula body of the quantifier and wrap it with (! ... :pattern ...)
    
    std::string trigger_str = format_triggers(triggers);
    std::string modified = assert_statement;
    
    // Manually parse the quantifier structure, as regex is difficult with nested parentheses
    modified = insert_triggers_manual(modified, trigger_str);
    
    return modified;
}

std::string TriggerProcessor::insert_triggers_manual(
    const std::string& text, 
    const std::string& trigger_str) {
    
    std::string result = text;
    
    // Find the position of the quantifier
    size_t pos = 0;
    while (pos < result.length()) {
        // Find forall or exists
        size_t forall_pos = result.find("(forall", pos);
        size_t exists_pos = result.find("(exists", pos);
        
        size_t quantifier_pos = std::string::npos;
        std::string quantifier_type;
        
        if (forall_pos != std::string::npos && (exists_pos == std::string::npos || forall_pos < exists_pos)) {
            quantifier_pos = forall_pos;
            quantifier_type = "forall";
        } else if (exists_pos != std::string::npos) {
            quantifier_pos = exists_pos;
            quantifier_type = "exists";
        }
        
        if (quantifier_pos == std::string::npos) break;
        
        // Parse from the quantifier
        size_t start = quantifier_pos;
        size_t curr = start + 1; // Skip the first '('
        
        // Skip "forall" or "exists"
        while (curr < result.length() && !std::isspace(result[curr]) && result[curr] != '(') {
            curr++;
        }
        
        // Skip whitespace
        while (curr < result.length() && std::isspace(result[curr])) {
            curr++;
        }
        
        // Find the start '(' of the variable list
        if (curr >= result.length() || result[curr] != '(') {
            pos = quantifier_pos + 1;
            continue;
        }
        
        // Parse the variable list
        size_t vars_start = curr;
        int paren_count = 1;
        curr++;
        
        while (curr < result.length() && paren_count > 0) {
            if (result[curr] == '(') paren_count++;
            else if (result[curr] == ')') paren_count--;
            curr++;
        }
        
        if (paren_count != 0) {
            pos = quantifier_pos + 1;
            continue;
        }
        
        size_t vars_end = curr;
        std::string vars = result.substr(vars_start, vars_end - vars_start);
        
        // Skip whitespace to find the formula body
        while (curr < result.length() && std::isspace(result[curr])) {
            curr++;
        }
        
        size_t body_start = curr;
        
        // Find the end of the entire quantifier expression
        paren_count = 1; // Already inside the quantifier's parentheses
        while (curr < result.length() && paren_count > 0) {
            if (result[curr] == '(') paren_count++;
            else if (result[curr] == ')') paren_count--;
            curr++;
        }
        
        if (paren_count != 0) {
            pos = quantifier_pos + 1;
            continue;
        }
        
        size_t end = curr;
        size_t body_end = end - 1; // Exclude the last ')'
        
        std::string body = result.substr(body_start, body_end - body_start);
        
        // Check if it's already wrapped with (! ... )
        std::string trimmed_body = body;
        // Remove leading/trailing whitespace
        size_t first = trimmed_body.find_first_not_of(" \t\n\r");
        size_t last = trimmed_body.find_last_not_of(" \t\n\r");
        if (first != std::string::npos && last != std::string::npos) {
            trimmed_body = trimmed_body.substr(first, last - first + 1);
        }
        
        std::string new_body;
        if (trimmed_body.length() > 2 && trimmed_body.substr(0, 2) == "(!" && trimmed_body.back() == ')') {
            // Already wrapped with (! ... ), insert triggers at the end
            new_body = trimmed_body.substr(0, trimmed_body.length() - 1) + " " + trigger_str + ")";
        } else {
            // Add the (! ... ) wrapper
            new_body = "(! " + body + " " + trigger_str + ")";
        }
        
        // Build the new quantifier expression
        std::string new_quantifier = "(" + quantifier_type + " " + vars + " " + new_body + ")";
        
        // Replace the old quantifier expression
        result = result.substr(0, start) + new_quantifier + result.substr(end);
        
        // Update position to continue searching for the next quantifier
        pos = start + new_quantifier.length();
    }
    
    return result;
}

bool TriggerProcessor::contains_quantifiers(const std::string& constraint) {
    return std::regex_search(constraint, quantifier_pattern_);
}

std::string TriggerProcessor::format_triggers(const std::vector<std::string>& triggers) {
    if (triggers.empty()) return "";
    
    std::stringstream ss;
    ss << ":pattern (";
    
    for (size_t i = 0; i < triggers.size(); ++i) {
        if (i > 0) ss << " ";
        
        // Check if the trigger already has parentheses, add them if not
        std::string trigger = triggers[i];
        if (trigger.front() != '(' || trigger.back() != ')') {
            ss << "(" << trigger << ")";
        } else {
            ss << trigger;
        }
    }
    
    ss << ")";
    return ss.str();
}

std::string TriggerProcessor::extract_assert_content(const std::string& assert_statement) {
    std::smatch match;
    if (std::regex_search(assert_statement, match, assert_pattern_)) {
        return match[1].str();
    }
    return assert_statement;
}

bool TriggerProcessor::is_trigger_applicable(const std::string& constraint, const std::string& trigger) {
    // Directly check if the trigger pattern exists in the constraint
    std::string clean_trigger = trigger;
    
    // Remove leading/trailing whitespace
    clean_trigger.erase(0, clean_trigger.find_first_not_of(" \t\n\r"));
    clean_trigger.erase(clean_trigger.find_last_not_of(" \t\n\r") + 1);
    
    if (clean_trigger.empty()) {
        return false;
    }
    
    // Handle two trigger formats:
    // 1. S-expression format: (f x) -> directly search for "(f x)" or similar patterns in the constraint
    // 2. Simple format: f x -> convert to "(f x)" and then search
    
    std::string search_pattern = clean_trigger;
    
    // If it's a simple format (no parentheses), convert to S-expression format
    if (clean_trigger.front() != '(' || clean_trigger.back() != ')') {
        search_pattern = "(" + clean_trigger + ")";
    }
    
    // Directly search for the trigger pattern in the constraint
    if (constraint.find(search_pattern) != std::string::npos) {
        return true;
    }
    
    // If direct match fails, try a more flexible match (handling whitespace differences)
    // Normalize multiple whitespace characters to a single space
    std::string normalized_constraint = std::regex_replace(constraint, std::regex(R"(\s+)"), " ");
    std::string normalized_pattern = std::regex_replace(search_pattern, std::regex(R"(\s+)"), " ");
    
    if (normalized_constraint.find(normalized_pattern) != std::string::npos) {
        return true;
    }
    
    if (g_config && g_config->log_level >= LogLevel::DEBUG) {
        std::cout << "Trigger pattern '" << search_pattern << "' not found in constraint, skipping trigger: " << trigger << std::endl;
    }
    
    return false;
}

std::string TriggerProcessor::normalize_expression(const std::string& expr) {
    std::string normalized = expr;
    
    // Remove extra whitespace
    normalized = std::regex_replace(normalized, std::regex(R"(\s+)"), " ");
    
    // Remove leading/trailing whitespace
    normalized.erase(0, normalized.find_first_not_of(" \t\n\r"));
    normalized.erase(normalized.find_last_not_of(" \t\n\r") + 1);
    
    return normalized;
}

bool TriggerProcessor::verify_expression_structure(const std::string& original, const std::string& modified) {
    // Check for matching parentheses
    auto count_parens = [](const std::string& s) {
        int count = 0;
        for (char c : s) {
            if (c == '(') count++;
            else if (c == ')') count--;
        }
        return count;
    };
    
    if (count_parens(original) != count_parens(modified)) {
        return false;
    }
    
    // Check if the number of basic keywords is consistent (assert, forall, exists, etc.)
    std::vector<std::string> keywords = {"assert", "forall", "exists", "and", "or", "not", "=", "<", ">"};
    
    for (const auto& keyword : keywords) {
        std::regex keyword_regex("\\b" + keyword + "\\b");
        
        auto count_keyword = [&](const std::string& s) {
            return std::distance(
                std::sregex_iterator(s.begin(), s.end(), keyword_regex),
                std::sregex_iterator()
            );
        };
        
        if (count_keyword(original) != count_keyword(modified)) {
            return false;
        }
    }
    
    return true;
}

bool TriggerProcessor::has_same_quantifier_structure(const std::string& original, const std::string& modified) {
    // Extract quantifier structure information
    auto extract_quantifier_info = [this](const std::string& s) {
        std::vector<std::pair<std::string, std::string>> quantifiers;
        std::sregex_iterator iter(s.begin(), s.end(), quantifier_pattern_);
        std::sregex_iterator end;
        
        for (; iter != end; ++iter) {
            quantifiers.push_back({iter->str(), ""});
        }
        return quantifiers;
    };
    
    auto orig_quantifiers = extract_quantifier_info(original);
    auto mod_quantifiers = extract_quantifier_info(modified);
    
    return orig_quantifiers.size() == mod_quantifiers.size();
}

} // namespace aquaforte 
