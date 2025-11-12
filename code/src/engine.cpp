#include "engine.h"
#include <iostream>
#include <filesystem>

namespace aquaforte {

// Helper function: extract case name from file path
std::string extract_case_name(const std::string& file_path) {
    std::filesystem::path path(file_path);
    return path.stem().string(); // Get filename without extension
}

AquaForteEngine::AquaForteEngine(const Config& config) 
    : config_(config) {
    
    parser_ = std::make_unique<SMTParser>();
    
    // Create solver, no longer using extra parameters
    solver_ = std::make_unique<SMTSolver>(config_.solver.binary, "", config_.solver.timeout);
    
    // Only create LLM client if API key is present
    if (!config_.llm.api_key.empty()) {
        llm_client_ = std::make_unique<LLMClient>(config_);
    }
    
    // Create special point constraint generator
    special_point_generator_ = std::make_unique<SpecialPointConstraintGenerator>();
    
    // Create trigger processor
    trigger_processor_ = std::make_unique<TriggerProcessor>();
}

AquaForteResult AquaForteEngine::solve_file(const std::string& file_path) {
    auto start = std::chrono::high_resolution_clock::now();
    
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "Solving file: " << file_path << std::endl;
        std::cout << "Using solver: " << config_.solver.binary << std::endl;
    }
    
    // Step 1: Parse the file
    auto parse_result = parser_->parse_file(file_path);
    
    if (!parse_result.success) {
        AquaForteResult result;
        result.result = SolverResult::ERROR;
        result.error_message = "File parsing failed: " + parse_result.error_message;
        auto end = std::chrono::high_resolution_clock::now();
        result.runtime = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
        return result;
    }
    
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "Found " << parse_result.uninterpreted_functions.size() << " uninterpreted functions" << std::endl;
    }
    
    // Step 2: Check if LLM enhancement is needed
    if (!parse_result.uninterpreted_functions.empty() && llm_client_) {
        return solve_with_llm(parse_result, file_path);
    } else {
        // Use the original solver directly
        return solve_direct(parse_result.content, file_path);
    }
}

AquaForteResult AquaForteEngine::solve_with_llm(const SMTParseResult& parse_result, const std::string& file_path) {
    auto start = std::chrono::high_resolution_clock::now();
    
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "Starting LLM-enhanced solving process" << std::endl;
    }
    
    // Generate a temporary JSON file
    std::string case_name = extract_case_name(file_path);
    std::string temp_json;
    
    // Always use output_dir to store files
    std::filesystem::create_directories(config_.output_dir);
    
    if (config_.save_intermediate) {
        // When saving intermediate files, use a meaningful name
        auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        temp_json = (std::filesystem::path(config_.output_dir) / (case_name + "_llm_functions_" + std::to_string(timestamp) + ".json")).string();
    } else {
        // When not saving intermediate files, also use the output directory, but with a more generic temporary filename
        temp_json = (std::filesystem::path(config_.output_dir) / (case_name + "_aquaforte_functions.json")).string();
    }
    
    // Call LLM to generate function definitions
    bool llm_success = llm_client_->generate_functions_json(
        parse_result.content,
        parse_result.uninterpreted_functions,
        temp_json
    );
    
    if (!llm_success) {
        AquaForteResult result;
        result.result = SolverResult::ERROR;
        result.error_message = "LLM function generation failed";
        result.llm_used = false;
        auto end = std::chrono::high_resolution_clock::now();
        result.runtime = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
        if (!config_.save_intermediate) {
            std::filesystem::remove(temp_json);
        }
        return result;
    }
    
    // After LLM successfully generates the JSON, call solve_with_json to handle the remaining logic
    // But first, save the current start time, because solve_with_json will restart the timer
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "LLM JSON generation complete, calling solve_with_json to handle solving logic" << std::endl;
    }
    
    // AquaForteResult result = solve_with_json(file_path, temp_json);
    
    // // Update the total runtime (including LLM generation time)
    // auto end = std::chrono::high_resolution_clock::now();
    // result.runtime = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    
    // // Decide whether to keep the JSON file based on the save_intermediate config
    // if (!config_.save_intermediate) {
    //     std::filesystem::remove(temp_json);
    // } else {
    //     if (config_.log_level >= LogLevel::INFO) {
    //         std::cout << "Intermediate JSON file saved: " << temp_json << std::endl;
    //     }
    // }
    
    // return result;
    AquaForteResult result;
    return result;
}

AquaForteResult AquaForteEngine::solve_direct(const std::string& smt_content, const std::string& file_path, const std::string& json_file) {
    auto start = std::chrono::high_resolution_clock::now();
    
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "Using original SMT solver (timeout " << config_.solver.timeout << "s)" << std::endl;
    }
    
    // Process content: if a JSON file is provided and triggers are enabled, try to insert triggers
    std::string content_for_solving = smt_content;
    bool triggers_applied = false;
    
    // if (!json_file.empty() && config_.solver.use_triggers) {
    //     // Read LLM response from JSON file (including triggers)
    //     auto llm_response = LLMClient::read_llm_response_from_json(json_file);
        
    //     if (!llm_response.triggers.empty()) {
    //         if (config_.log_level >= LogLevel::INFO) {
    //             std::cout << "Read " << llm_response.triggers.size() 
    //                       << " triggers from JSON file, attempting to insert into constraints" << std::endl;
    //         }
            
    //         auto trigger_result = trigger_processor_->insert_triggers_to_content(
    //             content_for_solving, llm_response.triggers);
            
    //         if (trigger_result.success) {
    //             content_for_solving = trigger_result.new_content;
    //             triggers_applied = true;
    //             if (config_.log_level >= LogLevel::INFO && trigger_result.triggers_inserted > 0) {
    //                 std::cout << "Successfully inserted triggers into " << trigger_result.triggers_inserted 
    //                           << " constraints" << std::endl;
    //             }
    //         } else {
    //             if (config_.log_level >= LogLevel::WARN) {
    //                 std::cerr << "Warning: Trigger insertion failed: " << trigger_result.error_message 
    //                           << ", continuing with original content" << std::endl;
    //             }
    //         }
    //     } else {
    //         if (config_.log_level >= LogLevel::INFO) {
    //             std::cout << "No triggers found in JSON file" << std::endl;
    //         }
    //     }
    // } else if (!json_file.empty() && !config_.solver.use_triggers) {
    //     if (config_.log_level >= LogLevel::INFO) {
    //         std::cout << "JSON file provided but triggers not enabled in config" << std::endl;
    //     }
    // }
    
    std::string case_suffix = file_path.empty() ? "direct" : extract_case_name(file_path) + "_direct";
    if (triggers_applied) {
        case_suffix += "_with_triggers";
    }
    
    auto solve_result = solver_->solve_content(
        content_for_solving,
        config_.output_dir,
        config_.save_intermediate,
        case_suffix
    );
    
    AquaForteResult result;
    result.result = solve_result.result;
    result.llm_used = false;
    result.functions_instantiated = 0;
    result.error_message = solve_result.error_message;
    
    auto end = std::chrono::high_resolution_clock::now();
    result.runtime = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    
    return result;
}

AquaForteResult AquaForteEngine::solve_with_special_point_constraints(
    const std::string& original_content,
    const std::vector<InstantiatedFunction>& instantiated_functions,
    const std::string& case_name) {
    
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "Starting special point constraint verification" << std::endl;
    }
    
    // Generate special point constraints
    auto constraint_result = special_point_generator_->generate_special_point_constraints(
        original_content, instantiated_functions);
    
    if (!constraint_result.success) {
        AquaForteResult result;
        result.result = SolverResult::ERROR;
        result.error_message = "Special point constraint generation failed: " + constraint_result.error_message;
        return result;
    }
    
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "Generated " << constraint_result.sub_problems.size() 
                  << " special point constraint sub-problems" << std::endl;
    }
    
    // Solve all sub-problems
    int unsat_count = 0;
    int non_unsat_count = 0;
    
    for (size_t i = 0; i < constraint_result.sub_problems.size(); ++i) {
        if (config_.log_level >= LogLevel::DEBUG) {
            std::cout << "Solving special point constraint sub-problem " << (i + 1) << "/" 
                      << constraint_result.sub_problems.size() << std::endl;
        }
        
        // Use 1-second timeout for each sub-problem
        auto sub_result = solver_->solve_content(
            constraint_result.sub_problems[i],
            config_.output_dir,
            config_.save_intermediate,
            case_name + "_special_point_" + std::to_string(i + 1),
            1  // 1-second timeout
        );
        
        if (sub_result.result == SolverResult::UNSAT) {
            unsat_count++;
        } else {
            // Any non-UNSAT result is considered unreliable
            non_unsat_count++;
            if (config_.log_level >= LogLevel::INFO) {
                std::cout << "Special point constraint sub-problem " << (i + 1) << " returned " 
                          << solver_result_to_string(sub_result.result) 
                          << ", special point constraint verification is unreliable" << std::endl;
            }
            
            // Immediately stop and return ERROR on non-UNSAT
            AquaForteResult result;
            result.result = SolverResult::ERROR;
            result.special_point_used = true;
            result.sub_problems_solved = static_cast<int>(i + 1);
            result.error_message = "Special point constraint sub-problem " + std::to_string(i + 1) + " returned " +
                                 solver_result_to_string(sub_result.result) + ", verification result is unreliable";
            return result;
        }
    }
    
    // If execution reaches here, all sub-problems returned UNSAT
    if (config_.log_level >= LogLevel::INFO) {
        std::cout << "Special point constraint verification complete: all " << unsat_count 
                  << " sub-problems returned UNSAT" << std::endl;
        std::cout << "All special point constraint sub-problems returned UNSAT, confirming original problem is UNSAT" << std::endl;
    }
    
    // Analyze the results
    AquaForteResult result;
    result.special_point_used = true;
    result.sub_problems_solved = static_cast<int>(constraint_result.sub_problems.size());
    result.result = SolverResult::UNSAT;
    
    return result;
}

} // namespace aquaforte 
