#pragma once

#include "config.h"
#include "smt_parser.h"
#include "smt_solver.h"
#include "llm_client.h"
#include "special_point_constraint.h"
#include "trigger_processor.h"
#include <chrono>
#include <memory>

namespace aquaforte {

struct AquaForteResult {
    SolverResult result;
    std::chrono::milliseconds runtime{0};
    bool llm_used = false;
    int functions_instantiated = 0;
    bool special_point_used = false;
    int sub_problems_solved = 0;
    std::string error_message;
};

class AquaForteEngine {
public:
    explicit AquaForteEngine(const Config& config);
    
    // Main solving interface
    AquaForteResult solve_file(const std::string& file_path);
    

private:
    const Config& config_;
    std::unique_ptr<SMTParser> parser_;
    std::unique_ptr<SMTSolver> solver_;
    std::unique_ptr<LLMClient> llm_client_;
    std::unique_ptr<SpecialPointConstraintGenerator> special_point_generator_;
    std::unique_ptr<TriggerProcessor> trigger_processor_;
    
    AquaForteResult solve_with_llm(const SMTParseResult& parse_result, const std::string& file_path);
    AquaForteResult solve_direct(const std::string& smt_content, const std::string& file_path = "", const std::string& json_file = "");
    
    // Enhanced verification using special point constraints
    AquaForteResult solve_with_special_point_constraints(
        const std::string& original_content,
        const std::vector<InstantiatedFunction>& instantiated_functions,
        const std::string& case_name
    );
};

} // namespace aquaforte 
