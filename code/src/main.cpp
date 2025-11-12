#include "config.h"
#include "engine.h"
#include <iostream>
#include <filesystem>
#include <vector>
#include <string>

using namespace aquaforte;

void print_usage(const char* program_name) {
    std::cout << "AquaForte - LLM-Enhanced SMT Solver\n\n";
    std::cout << "Usage:\n";
    std::cout << "  " << program_name << " [options] <smt_file>\n";
    std::cout << "\nBasic Options:\n";
    std::cout << "  --help, -h              Show this help message\n";
    std::cout << "  --config <file>         Specify config file path\n";
    std::cout << "  --print-config          Print current configuration\n";

    
    std::cout << "\nRun Modes:\n";
    std::cout << "  --mode <mode>           Run mode (full|llm-only|solver-only)\n";
    std::cout << "  --llm-only              Only run LLM to generate function definitions\n";
    std::cout << "  --solver-only           Run only the solver\n";
    
    std::cout << "\nLogging Options:\n";
    std::cout << "  --log-level <level>     Log level (quiet|error|warn|info|debug|verbose)\n";
    std::cout << "  --verbose, -v           Verbose output (equivalent to --log-level verbose)\n";
    std::cout << "  --quiet, -q             Quiet mode (equivalent to --log-level quiet)\n";
    std::cout << "  --debug                 Debug mode (equivalent to --log-level debug)\n";
    
    std::cout << "\nLLM Options:\n";
    std::cout << "  --llm-model <model>     LLM model name\n";
    std::cout << "  --llm-api-key <key>     LLM API key\n";
    std::cout << "  --llm-temperature <val> LLM temperature (0.0-2.0)\n";
    std::cout << "  --llm-timeout <sec>     LLM request timeout\n";
    std::cout << "  --llm-intermediate-timeout <sec>  LLM intermediate verification solver timeout\n";
    
    std::cout << "\nSolver Options:\n";
    std::cout << "  --solver <path>         Specify solver binary path\n";
    std::cout << "  --solver-args <args>    Extra arguments for the solver\n";
    std::cout << "  --timeout <sec>         Solver timeout\n";
    std::cout << "  --solver-timeout <sec>   Solver timeout (same as --timeout)\n";
    
    std::cout << "\nOutput Options:\n";
    std::cout << "  --output-dir <dir>      Output directory\n";
    std::cout << "  --save-intermediate     Save intermediate result files\n";
    std::cout << "  --no-timing             Do not display execution time\n";
    std::cout << "  --result-only           Only output the final result (sat|unsat|unknown|timeout|error)\n";
    
    std::cout << "\nEnvironment Variables:\n";
    std::cout << "  AQUAFORTE_LLM_API_KEY   LLM API key\n";
    std::cout << "  OPENAI_API_KEY          OpenAI API key (compatible)\n";
    std::cout << "  AQUAFORTE_LLM_MODEL     LLM model name\n";
    std::cout << "  AQUAFORTE_SOLVER_BINARY Solver binary path\n";
    std::cout << "  AQUAFORTE_LOG_LEVEL     Log level\n";
    std::cout << "  VERBOSE                 Verbose output (compatible)\n";
    
    std::cout << "\nConfig File:\n";
    std::cout << "  Default config file: aquaforte.conf\n";
    std::cout << "  Configuration priority: Command-line > Environment > Config file > Defaults\n";
    
    std::cout << "\nExamples:\n";
    std::cout << "  # Basic usage\n";
    std::cout << "  " << program_name << " test/example.smt2\n\n";
    std::cout << "  # Solver-only mode\n";
    std::cout << "  " << program_name << " --solver-only test/example.smt2\n\n";
    std::cout << "  # Use a custom solver\n";
    std::cout << "  " << program_name << " --solver /usr/bin/cvc5 test/example.smt2\n\n";
    std::cout << "  # Verbose mode\n";
    std::cout << "  " << program_name << " --verbose test/example.smt2\n\n";
    std::cout << "  # Use a config file\n";
    std::cout << "  " << program_name << " --config my_config.conf test/example.smt2\n";
}

void print_result(const AquaForteResult& result, const std::string& file_path) {
    if (g_config->result_only_output) {
        std::cout << solver_result_to_string(result.result) << std::endl;
        return;
    }
    
    std::cout << "\n======== Solving Result ========\n";
    std::cout << "File: " << file_path << "\n";
    std::cout << "Result: " << solver_result_to_string(result.result) << "\n";
    if (g_config->show_timing) {
        std::cout << "Time: " << result.runtime.count() << "ms\n";
    }
    std::cout << "LLM Enhanced: " << (result.llm_used ? "Yes" : "No") << "\n";
    if (result.llm_used) {
        std::cout << "Instantiated Functions: " << result.functions_instantiated << "\n";
    }
    if (!result.error_message.empty()) {
        std::cout << "Error Message: " << result.error_message << "\n";
    }
    std::cout << "==========================\n\n";
}

int main(int argc, char* argv[]) {
    try {
        // Parse command line arguments
        auto cmd_result = CommandLineParser::parse(argc, argv);
        
        // Handle errors
        if (!cmd_result.error_message.empty()) {
            std::cerr << "Error: " << cmd_result.error_message << "\n\n";
            CommandLineParser::print_usage(argv[0]);
            return 1;
        }
        
        // Handle help request
        if (cmd_result.show_help) {
            CommandLineParser::print_usage(argv[0]);
            return 0;
        }
        
        // Set global config
        g_config = std::move(cmd_result.config);
        
        // Handle special commands
        if (cmd_result.print_config) {
            g_config->print_config();
            return 0;
        }
        
        // Output config summary
        if (g_config->log_level >= LogLevel::INFO) {
            std::cout << "AquaForte Configuration: " << g_config->get_summary() << "\n\n";
        }
        
        // Create engine
        AquaForteEngine engine(*g_config);
        
        // Execute corresponding action based on run mode
        switch (g_config->run_mode) {
            case RunMode::SOLVER_ONLY: {
                if (g_config->log_level >= LogLevel::INFO) {
                    std::cout << "Running in solver-only mode...\n";
                }
                
                // Create a temporary engine config with LLM disabled
                auto temp_config = *g_config;
                temp_config.llm.api_key = "";  // Clear API key to disable LLM
                
                AquaForteEngine solver_engine(temp_config);
                auto result = solver_engine.solve_file(cmd_result.input_file);
                print_result(result, cmd_result.input_file);
                break;
            }
            
            case RunMode::FULL:
            default: {
                if (g_config->log_level >= LogLevel::INFO) {
                    std::cout << "Running in full mode...\n";
                }
                auto result = engine.solve_file(cmd_result.input_file);
                print_result(result, cmd_result.input_file);
                break;
            }
        }
        
    } catch (const ConfigError& e) {
        std::cerr << "Configuration Error: " << e.what() << "\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    
    return 0;
} 
