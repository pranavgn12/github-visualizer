#include "graph/repository.h"

Graph CreateDummyRepository(const std::string& owner, const std::string& repo) {
    Graph graph;

    const std::string baseUrl =
    "https://github.com/" + owner + "/" + repo;

    // Create the repository root.
    NodeId root = graph.AddNode(
        0,
        NodeType::Repository,
        repo,
        "",
        baseUrl
    );

    // The repository's immediate children should be visible.
    graph.SetExpanded(root, true);

    // Helper functions for creating directories and files.
    auto addDirectory = [&](NodeId parent,
                            const std::string& name,
                            const std::string& parentPath) {
        std::string path = parentPath.empty()
        ? name
        : parentPath + "/" + name;

        return graph.AddNode(
            parent,
            NodeType::Directory,
            name,
            path,
            baseUrl + "/tree/main/" + path
        );
                            };

                            auto addFile = [&](NodeId parent,
                                               const std::string& name,
                                               const std::string& parentPath) {
                                std::string path = parentPath.empty()
                                ? name
                                : parentPath + "/" + name;

                                return graph.AddNode(
                                    parent,
                                    NodeType::File,
                                    name,
                                    path,
                                    baseUrl + "/blob/main/" + path
                                );
                                               };

                                               // --------------------------------------------------
                                               // backend/
                                               // --------------------------------------------------

                                               NodeId backend = addDirectory(root, "backend", "");
                                               addFile(backend, "auth.py", "backend");
                                               addFile(backend, "auth_utils.py", "backend");

                                               // backend/benchmark/
                                               NodeId benchmark = addDirectory(backend, "benchmark", "backend");
                                               addFile(benchmark, "benchmark_pattern_memory.py", "backend/benchmark");
                                               addFile(benchmark, "BGE_OFFLINE_README.md", "backend/benchmark");
                                               addFile(benchmark, "bge_similarity_offline.py", "backend/benchmark");
                                               addFile(benchmark, "conversation_evaluation prompt.txt", "backend/benchmark");
                                               addFile(benchmark, "conversatiuon_evaluation_old.txt", "backend/benchmark");
                                               addFile(benchmark, "coversation_evaultion_result.json", "backend/benchmark");

                                               // backend/benchmark/datasets/
                                               NodeId datasets = addDirectory(benchmark, "datasets", "backend/benchmark");
                                               addFile(datasets, "episode_detector_benchmark_50.json", "backend/benchmark/datasets");
                                               addFile(datasets, "knowledge_rag_q.json", "backend/benchmark/datasets");
                                               addFile(datasets, "long_term_memeory_dataset.json", "backend/benchmark/datasets");
                                               addFile(datasets, "long_term_memory_benchmark(old).json", "backend/benchmark/datasets");
                                               addFile(datasets, "pattern_benchmark.json", "backend/benchmark/datasets");
                                               addFile(datasets, "turn_analyzer_dataset.json", "backend/benchmark/datasets");
                                               addFile(datasets, "validate_pattern_detection_datset.py", "backend/benchmark/datasets");

                                               addFile(benchmark, "episode_detection_benchmark.py", "backend/benchmark");
                                               addFile(benchmark, "episode_detection_benchmark_results.json", "backend/benchmark");
                                               addFile(benchmark, "evaluate_pattern_memory_positive_cases.py", "backend/benchmark");
                                               addFile(benchmark, "knowledge_rag_benchmark_answer_only.py", "backend/benchmark");
                                               addFile(benchmark, "knowledge_rag_benchmark.py", "backend/benchmark");
                                               addFile(benchmark, "long_term_memory_benchmark(old).py", "backend/benchmark");
                                               addFile(benchmark, "long_term_memory_benchmark.py", "backend/benchmark");
                                               addFile(benchmark, "LONG_TERM_MEMORY_BENCHMARK_README.md", "backend/benchmark");

                                               // backend/benchmark/__pycache__/
                                               NodeId benchmarkPycache = addDirectory(benchmark, "__pycache__", "backend/benchmark");
                                               addFile(benchmarkPycache, "bge_similarity_offline.cpython-313.pyc", "backend/benchmark/__pycache__");
                                               addFile(benchmarkPycache, "knowledge_rag_benchmark.cpython-313.pyc", "backend/benchmark/__pycache__");
                                               addFile(benchmarkPycache, "long_term_memory_benchmark.cpython-313.pyc", "backend/benchmark/__pycache__");

                                               addFile(benchmark, "README.md", "backend/benchmark");

                                               // backend/benchmark/results/
                                               NodeId results = addDirectory(benchmark, "results", "backend/benchmark");

                                               NodeId krag1 = addDirectory(results, "knowledge_rag_benchmark_20261120_193725", "backend/benchmark/results");
                                               addFile(krag1, "run_metadata.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_193725");

                                               NodeId krag2 = addDirectory(results, "knowledge_rag_benchmark_20261120_193836", "backend/benchmark/results");
                                               addFile(krag2, "ground_truth.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_193836");
                                               addFile(krag2, "review_state.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_193836");
                                               addFile(krag2, "run_metadata.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_193836");

                                               NodeId krag3 = addDirectory(results, "knowledge_rag_benchmark_20261120_201246", "backend/benchmark/results");
                                               addFile(krag3, "answer_metrics.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "answer_per_question.csv", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "answer_per_question.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "answer_review.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "ground_truth.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "metrics.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "per_question_metrics.csv", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "per_question_metrics.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "retrieval_results.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "review_state.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");
                                               addFile(krag3, "run_metadata.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_201246");

                                               NodeId krag4 = addDirectory(results, "knowledge_rag_benchmark_20261120_215641", "backend/benchmark/results");
                                               addFile(krag4, "ground_truth.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215641");
                                               addFile(krag4, "review_state.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215641");
                                               addFile(krag4, "run_metadata.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215641");

                                               NodeId krag5 = addDirectory(results, "knowledge_rag_benchmark_20261120_215809", "backend/benchmark/results");
                                               addFile(krag5, "answer_metrics.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "answer_per_question.csv", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "answer_per_question.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "answer_review.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "ground_truth.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "metrics.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "per_question_metrics.csv", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "per_question_metrics.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "retrieval_cache.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "retrieval_results.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "review_state.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");
                                               addFile(krag5, "run_metadata.json", "backend/benchmark/results/knowledge_rag_benchmark_20261120_215809");

                                               NodeId ltm1 = addDirectory(results, "long_term_memory_20261121_215912", "backend/benchmark/results");
                                               addFile(ltm1, "generated_memories.json", "backend/benchmark/results/long_term_memory_20261121_215912");
                                               addFile(ltm1, "llm_judge_results.json", "backend/benchmark/results/long_term_memory_20261121_215912");
                                               addFile(ltm1, "rule_based_results.json", "backend/benchmark/results/long_term_memory_20261121_215912");
                                               addFile(ltm1, "run_metadata.json", "backend/benchmark/results/long_term_memory_20261121_215912");

                                               NodeId ltm2 = addDirectory(results, "long_term_memory_20261122_000347", "backend/benchmark/results");
                                               addFile(ltm2, "generated_memories.json", "backend/benchmark/results/long_term_memory_20261122_000347");
                                               addFile(ltm2, "llm_judge_results.json", "backend/benchmark/results/long_term_memory_20261122_000347");
                                               addFile(ltm2, "rule_based_results.json", "backend/benchmark/results/long_term_memory_20261122_000347");
                                               addFile(ltm2, "run_metadata.json", "backend/benchmark/results/long_term_memory_20261122_000347");

                                               NodeId ltm3 = addDirectory(results, "long_term_memory_20261122_000635", "backend/benchmark/results");
                                               addFile(ltm3, "generated_memories.json", "backend/benchmark/results/long_term_memory_20261122_000635");
                                               addFile(ltm3, "llm_judge_results.json", "backend/benchmark/results/long_term_memory_20261122_000635");
                                               addFile(ltm3, "rule_based_results.json", "backend/benchmark/results/long_term_memory_20261122_000635");
                                               addFile(ltm3, "run_metadata.json", "backend/benchmark/results/long_term_memory_20261122_000635");

                                               NodeId ltm4 = addDirectory(results, "long_term_memory_20261122_000730", "backend/benchmark/results");
                                               addFile(ltm4, "generated_memories.json", "backend/benchmark/results/long_term_memory_20261122_000730");
                                               addFile(ltm4, "llm_judge_results.json", "backend/benchmark/results/long_term_memory_20261122_000730");
                                               addFile(ltm4, "rule_based_results.json", "backend/benchmark/results/long_term_memory_20261122_000730");
                                               addFile(ltm4, "run_metadata.json", "backend/benchmark/results/long_term_memory_20261122_000730");

                                               NodeId ltm5 = addDirectory(results, "long_term_memory_20261122_000845", "backend/benchmark/results");
                                               addFile(ltm5, "generated_memories.json", "backend/benchmark/results/long_term_memory_20261122_000845");
                                               addFile(ltm5, "llm_judge_results.json", "backend/benchmark/results/long_term_memory_20261122_000845");
                                               addFile(ltm5, "per_sample_metrics.csv", "backend/benchmark/results/long_term_memory_20261122_000845");
                                               addFile(ltm5, "rule_based_results.json", "backend/benchmark/results/long_term_memory_20261122_000845");
                                               addFile(ltm5, "run_metadata.json", "backend/benchmark/results/long_term_memory_20261122_000845");
                                               addFile(ltm5, "summary.json", "backend/benchmark/results/long_term_memory_20261122_000845");

                                               NodeId ltm6 = addDirectory(results, "long_term_memory_20261124_212604", "backend/benchmark/results");
                                               addFile(ltm6, "checkpoint.json", "backend/benchmark/results/long_term_memory_20261124_212604");
                                               addFile(ltm6, "generated_memories.json", "backend/benchmark/results/long_term_memory_20261124_212604");
                                               addFile(ltm6, "llm_judge_results.json", "backend/benchmark/results/long_term_memory_20261124_212604");
                                               addFile(ltm6, "per_sample_metrics.csv", "backend/benchmark/results/long_term_memory_20261124_212604");
                                               addFile(ltm6, "run_metadata.json", "backend/benchmark/results/long_term_memory_20261124_212604");
                                               addFile(ltm6, "semantic_similarity_results.json", "backend/benchmark/results/long_term_memory_20261124_212604");
                                               addFile(ltm6, "summary.json", "backend/benchmark/results/long_term_memory_20261124_212604");

                                               NodeId ltm7 = addDirectory(results, "long_term_memory_20261124_213336", "backend/benchmark/results");
                                               NodeId bgeOffline = addDirectory(ltm7, "bge_offline", "backend/benchmark/results/long_term_memory_20261124_213336");
                                               addFile(bgeOffline, "bge_similarity_offline_per_sample.csv", "backend/benchmark/results/long_term_memory_20261124_213336/bge_offline");
                                               addFile(bgeOffline, "bge_similarity_offline_results.json", "backend/benchmark/results/long_term_memory_20261124_213336/bge_offline");
                                               addFile(bgeOffline, "bge_similarity_offline_summary.json", "backend/benchmark/results/long_term_memory_20261124_213336/bge_offline");
                                               addFile(ltm7, "checkpoint.json", "backend/benchmark/results/long_term_memory_20261124_213336");
                                               addFile(ltm7, "generated_memories.json", "backend/benchmark/results/long_term_memory_20261124_213336");
                                               addFile(ltm7, "llm_judge_results.json", "backend/benchmark/results/long_term_memory_20261124_213336");
                                               addFile(ltm7, "per_sample_metrics.csv", "backend/benchmark/results/long_term_memory_20261124_213336");
                                               addFile(ltm7, "run_metadata.json", "backend/benchmark/results/long_term_memory_20261124_213336");
                                               addFile(ltm7, "semantic_similarity_results.json", "backend/benchmark/results/long_term_memory_20261124_213336");
                                               addFile(ltm7, "summary.json", "backend/benchmark/results/long_term_memory_20261124_213336");

                                               addFile(results, "pattern_memory_benchmark_results.json", "backend/benchmark/results");
                                               addFile(results, "positive_only_report.json", "backend/benchmark/results");
                                               addFile(results, "turn_analyzer_results.json", "backend/benchmark/results");

                                               addFile(benchmark, "test_knowledge_rag_benchmark.py", "backend/benchmark");

                                               // backend/benchmark/tests/
                                               NodeId benchmarkTests = addDirectory(benchmark, "tests", "backend/benchmark");
                                               NodeId benchmarkTestsPycache = addDirectory(benchmarkTests, "__pycache__", "backend/benchmark/tests");
                                               addFile(benchmarkTestsPycache, "test_bge_similarity_offline.cpython-313.pyc", "backend/benchmark/tests/__pycache__");
                                               addFile(benchmarkTestsPycache, "test_knowledge_rag_benchmark.cpython-313.pyc", "backend/benchmark/tests/__pycache__");
                                               addFile(benchmarkTestsPycache, "test_long_term_memory_benchmark.cpython-313.pyc", "backend/benchmark/tests/__pycache__");
                                               addFile(benchmarkTests, "test_bge_similarity_offline.py", "backend/benchmark/tests");
                                               addFile(benchmarkTests, "test_knowledge_rag_benchmark.py", "backend/benchmark/tests");
                                               addFile(benchmarkTests, "test_long_term_memory_benchmark(old).py", "backend/benchmark/tests");
                                               addFile(benchmarkTests, "test_long_term_memory_benchmark.py", "backend/benchmark/tests");

                                               addFile(benchmark, "turn_analyzer_benchmark.py", "backend/benchmark");

                                               addFile(backend, "chats.py", "backend");
                                               addFile(backend, "database.py", "backend");
                                               addFile(backend, "inspect_knowledge_tables.py", "backend");

                                               // backend/knowledge/
                                               NodeId knowledge = addDirectory(backend, "knowledge", "backend");
                                               addFile(knowledge, "depression-in-adults-treatment-and-management-pdf-66143832307909.pdf", "backend/knowledge");
                                               addFile(knowledge, "generalised-anxiety-disorder-and-panic-disorder-in-adults-management-pdf-35109387756997.pdf", "backend/knowledge");
                                               addFile(knowledge, "posttraumatic-stress-disorder-pdf-66141601777861.pdf", "backend/knowledge");
                                               addFile(knowledge, "Psychological interventions implementation manual.pdf", "backend/knowledge");
                                               addFile(knowledge, "Psychological self-help interventions.pdf", "backend/knowledge");
                                               addFile(knowledge, "selfharm-assessment-management-and-preventing-recurrence-pdf-66143837346757.pdf", "backend/knowledge");
                                               addFile(knowledge, "WHO mhGAP.pdf", "backend/knowledge");
                                               addFile(knowledge, "WHO_MSD_MER_18.5_eng.pdf", "backend/knowledge");

                                               // backend/knowledge_extraction_reports/
                                               NodeId reports = addDirectory(backend, "knowledge_extraction_reports", "backend");
                                               addFile(reports, "depression-in-adults-treatment-and-management-pdf-66143832307909.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "depression-in-adults-treatment-and-management-pdf-66143832307909.pdf.extraction_report.json", "backend/knowledge_extraction_reports");
                                               addFile(reports, "generalised-anxiety-disorder-and-panic-disorder-in-adults-management-pdf-35109387756997.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "generalised-anxiety-disorder-and-panic-disorder-in-adults-management-pdf-35109387756997.pdf.extraction_report.json", "backend/knowledge_extraction_reports");
                                               addFile(reports, "posttraumatic-stress-disorder-pdf-66141601777861.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "posttraumatic-stress-disorder-pdf-66141601777861.pdf.extraction_report.json", "backend/knowledge_extraction_reports");
                                               addFile(reports, "Psychological_interventions_implementation_manual.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "Psychological_interventions_implementation_manual.pdf.extraction_report.json", "backend/knowledge_extraction_reports");
                                               addFile(reports, "Psychological_self-help_interventions.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "Psychological_self-help_interventions.pdf.extraction_report.json", "backend/knowledge_extraction_reports");
                                               addFile(reports, "selfharm-assessment-management-and-preventing-recurrence-pdf-66143837346757.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "selfharm-assessment-management-and-preventing-recurrence-pdf-66143837346757.pdf.extraction_report.json", "backend/knowledge_extraction_reports");
                                               addFile(reports, "WHO_mhGAP.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "WHO_mhGAP.pdf.extraction_report.json", "backend/knowledge_extraction_reports");
                                               addFile(reports, "WHO_MSD_MER_18.5_eng.pdf.chunks.jsonl", "backend/knowledge_extraction_reports");
                                               addFile(reports, "WHO_MSD_MER_18.5_eng.pdf.extraction_report.json", "backend/knowledge_extraction_reports");

                                               addFile(backend, "main.py", "backend");
                                               addFile(backend, "models.py", "backend");

                                               // backend/__pycache__/
                                               NodeId backendPycache = addDirectory(backend, "__pycache__", "backend");
                                               addFile(backendPycache, "auth.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "auth_utils.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "auth_utils.cpython-314.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "chats.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "database.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "database.cpython-314.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "dump_backend.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "inspect_knowledge_tables.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "main.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "main.cpython-314.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "models.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "models.cpython-314.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "test1.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "test.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "test_db.cpython-313.pyc", "backend/__pycache__");
                                               addFile(backendPycache, "test_db.cpython-313-pytest-9.0.2.pyc", "backend/__pycache__");

                                               // backend/routers/
                                               NodeId routers = addDirectory(backend, "routers", "backend");
                                               addFile(routers, "auth.py", "backend/routers");
                                               addFile(routers, "chats.py", "backend/routers");
                                               addFile(routers, "documents.py", "backend/routers");
                                               addFile(routers, "__init__.py", "backend/routers");
                                               addFile(routers, "memory.py", "backend/routers");
                                               addFile(routers, "messages.py", "backend/routers");
                                               addFile(routers, "profile.py", "backend/routers");

                                               NodeId routersPycache = addDirectory(routers, "__pycache__", "backend/routers");
                                               addFile(routersPycache, "auth.cpython-313.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "auth.cpython-314.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "chats.cpython-313.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "chats.cpython-314.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "documents.cpython-313.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "documents.cpython-314.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "__init__.cpython-313.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "__init__.cpython-314.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "memory.cpython-313.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "memory.cpython-314.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "messages.cpython-313.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "messages.cpython-314.pyc", "backend/routers/__pycache__");
                                               addFile(routersPycache, "profile.cpython-313.pyc", "backend/routers/__pycache__");

                                               // backend/schemas/
                                               NodeId schemas = addDirectory(backend, "schemas", "backend");
                                               addFile(schemas, "__init__.py", "backend/schemas");
                                               addFile(schemas, "profile.py", "backend/schemas");

                                               NodeId schemasPycache = addDirectory(schemas, "__pycache__", "backend/schemas");
                                               addFile(schemasPycache, "__init__.cpython-313.pyc", "backend/schemas/__pycache__");
                                               addFile(schemasPycache, "profile.cpython-313.pyc", "backend/schemas/__pycache__");

                                               // backend/scripts/
                                               NodeId scripts = addDirectory(backend, "scripts", "backend");
                                               addFile(scripts, "build_knowledge_db.py", "backend/scripts");

                                               NodeId scriptsPycache = addDirectory(scripts, "__pycache__", "backend/scripts");
                                               addFile(scriptsPycache, "build_knowledge_db.cpython-313.pyc", "backend/scripts/__pycache__");

                                               // backend/services/
                                               NodeId services = addDirectory(backend, "services", "backend");

                                               // backend/services/ai/
                                               NodeId ai = addDirectory(services, "ai", "backend/services");
                                               addFile(ai, "episode_detector.py", "backend/services/ai");
                                               addFile(ai, "episode_manager.py", "backend/services/ai");
                                               addFile(ai, "episode_summarizer.py", "backend/services/ai");
                                               addFile(ai, "__init.py__", "backend/services/ai");
                                               addFile(ai, "json_parser.py", "backend/services/ai");
                                               addFile(ai, "knowledge_rag.py", "backend/services/ai");
                                               addFile(ai, "long_term_memory.py", "backend/services/ai");
                                               addFile(ai, "memory_consolidator.py", "backend/services/ai");
                                               addFile(ai, "memory_rag.py", "backend/services/ai");
                                               addFile(ai, "mood_detector.py", "backend/services/ai");
                                               addFile(ai, "orchestrator.py", "backend/services/ai");
                                               addFile(ai, "pattern_detector.py", "backend/services/ai");
                                               addFile(ai, "pattern_memory_analyzer.py", "backend/services/ai");
                                               addFile(ai, "profile.py", "backend/services/ai");

                                               // backend/services/ai/prompts/
                                               NodeId aiPrompts = addDirectory(ai, "prompts", "backend/services/ai");
                                               addFile(aiPrompts, "episode_detector_prompt.py", "backend/services/ai/prompts");
                                               addFile(aiPrompts, "episode_summary_prompt.py", "backend/services/ai/prompts");
                                               addFile(aiPrompts, "memory_consolidator_prompt.py", "backend/services/ai/prompts");
                                               addFile(aiPrompts, "mood_prompt.py", "backend/services/ai/prompts");
                                               addFile(aiPrompts, "profile_generator_prompt.py", "backend/services/ai/prompts");

                                               NodeId aiPromptsPycache = addDirectory(aiPrompts, "__pycache__", "backend/services/ai/prompts");
                                               addFile(aiPromptsPycache, "episode_detector_prompt.cpython-313.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "episode_detector_prompt.cpython-314.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "episode_summary_prompt.cpython-313.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "episode_summary_prompt.cpython-314.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "memory_consolidator_prompt.cpython-313.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "memory_consolidator_prompt.cpython-314.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "mood_prompt.cpython-313.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "mood_prompt.cpython-314.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "profile_generator_prompt.cpython-313.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "profile_generator_prompt.cpython-314.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "reflection_prompt.cpython-313.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "reflection_prompt.cpython-314.pyc", "backend/services/ai/prompts/__pycache__");
                                               addFile(aiPromptsPycache, "turn_analyzer_prompt.cpython-313.pyc", "backend/services/ai/prompts/__pycache__");

                                               addFile(aiPrompts, "reflection_prompt.py", "backend/services/ai/prompts");
                                               addFile(aiPrompts, "turn_analyzer_prompt.py", "backend/services/ai/prompts");

                                               // backend/services/ai/__pycache__/
                                               NodeId aiPycache = addDirectory(ai, "__pycache__", "backend/services/ai");
                                               addFile(aiPycache, "dump_ai.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "episode_detector.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "episode_detector.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "episode_manager.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "episode_manager.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "episode_summarizer.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "episode_summarizer.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "json_parser.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "json_parser.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "knowledge_rag.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "knowledge_rag.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "long_term_memory.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "long_term_memory.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "memory_consolidator.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "memory_consolidator.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "memory_rag.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "memory_rag.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "mood_detector.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "mood_detector.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "mood_tracker.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "orchestrator.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "orchestrator.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "pattern_detector.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "pattern_detector.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "pattern_memory_analyzer.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "profile.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "profile.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "reflection.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "reflection_generator.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "reflection_generator.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "short_term_memory.cpython-313.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "short_term_memory.cpython-314.pyc", "backend/services/ai/__pycache__");
                                               addFile(aiPycache, "turn_analyzer.cpython-313.pyc", "backend/services/ai/__pycache__");

                                               // backend/services/ai/rag/
                                               NodeId rag = addDirectory(ai, "rag", "backend/services/ai");
                                               addFile(rag, "context_selector.py", "backend/services/ai/rag");
                                               addFile(rag, "identifier_utils.py", "backend/services/ai/rag");
                                               addFile(rag, "__init__.py", "backend/services/ai/rag");
                                               addFile(rag, "local_retriever.py", "backend/services/ai/rag");

                                               NodeId ragPrompts = addDirectory(rag, "prompts", "backend/services/ai/rag");
                                               addFile(ragPrompts, "context_selection.py", "backend/services/ai/rag/prompts");
                                               NodeId ragPromptsPycache = addDirectory(ragPrompts, "__pycache__", "backend/services/ai/rag/prompts");
                                               addFile(ragPromptsPycache, "context_selection.cpython-313.pyc", "backend/services/ai/rag/prompts/__pycache__");
                                               addFile(ragPromptsPycache, "query_analysis.cpython-313.pyc", "backend/services/ai/rag/prompts/__pycache__");
                                               addFile(ragPromptsPycache, "query_generation.cpython-313.pyc", "backend/services/ai/rag/prompts/__pycache__");
                                               addFile(ragPromptsPycache, "relevance_evaluation.cpython-313.pyc", "backend/services/ai/rag/prompts/__pycache__");
                                               addFile(ragPrompts, "query_analysis.py", "backend/services/ai/rag/prompts");
                                               addFile(ragPrompts, "query_generation.py", "backend/services/ai/rag/prompts");
                                               addFile(ragPrompts, "relevance_evaluation.py", "backend/services/ai/rag/prompts");

                                               NodeId ragPycache = addDirectory(rag, "__pycache__", "backend/services/ai/rag");
                                               addFile(ragPycache, "context_selector.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "identifier_utils.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "__init__.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "__init__.cpython-315.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "local_retriever.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "query_analyzer.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "query_analyzer.cpython-315.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "query_generator.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "rag_pipeline.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "rag_pipeline.cpython-315.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "relevance_evaluator.cpython-313.pyc", "backend/services/ai/rag/__pycache__");
                                               addFile(ragPycache, "web_retriever.cpython-313.pyc", "backend/services/ai/rag/__pycache__");

                                               addFile(rag, "query_analyzer.py", "backend/services/ai/rag");
                                               addFile(rag, "query_generator.py", "backend/services/ai/rag");
                                               addFile(rag, "rag_pipeline.py", "backend/services/ai/rag");
                                               addFile(rag, "README (1).md", "backend/services/ai/rag");
                                               addFile(rag, "relevance_evaluator.py", "backend/services/ai/rag");

                                               NodeId ragTest = addDirectory(rag, "test", "backend/services/ai/rag");
                                               addFile(ragTest, "inspect_knowledge_chunks.py", "backend/services/ai/rag/test");
                                               addFile(ragTest, "inspect_knowledge_tables.py", "backend/services/ai/rag/test");
                                               NodeId ragTestPycache = addDirectory(ragTest, "__pycache__", "backend/services/ai/rag/test");
                                               addFile(ragTestPycache, "inspect_knowledge_chunks.cpython-313.pyc", "backend/services/ai/rag/test/__pycache__");
                                               addFile(ragTestPycache, "inspect_knowledge_tables.cpython-313.pyc", "backend/services/ai/rag/test/__pycache__");

                                               addFile(rag, "web_retriever.py", "backend/services/ai/rag");

                                               addFile(ai, "reflection_generator.py", "backend/services/ai");
                                               addFile(ai, "short_term_memory.py", "backend/services/ai");
                                               addFile(ai, "turn_analyzer.py", "backend/services/ai");

                                               addFile(services, "conversation_context.py", "backend/services");
                                               addFile(services, "knowledge_service.py", "backend/services");
                                               addFile(services, "llm_provider.py", "backend/services");
                                               addFile(services, "llm_provider.py.bak", "backend/services");
                                               addFile(services, "llm.py", "backend/services");
                                               addFile(services, "memory_service.py", "backend/services");
                                               addFile(services, "profile_service.py", "backend/services");
                                               addFile(services, "prompt_builder.py", "backend/services");

                                               NodeId servicesPycache = addDirectory(services, "__pycache__", "backend/services");
                                               addFile(servicesPycache, "conversation_context.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "gemini.cpython-314.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "knowledge_service.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "llm.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "llm.cpython-314.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "llm_provider.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "llm_provider.cpython-314.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "llm_provider.cpython-315.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "memory_service.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "orchestrator.cpython-314.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "profile_service.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "prompt_builder.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "prompt_builder.cpython-314.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "settings.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "title_generator.cpython-313.pyc", "backend/services/__pycache__");
                                               addFile(servicesPycache, "title_generator.cpython-314.pyc", "backend/services/__pycache__");

                                               addFile(services, "settings.py", "backend/services");
                                               addFile(services, "title_generator.py", "backend/services");

                                               // backend/tests/
                                               NodeId backendTests = addDirectory(backend, "tests", "backend");
                                               NodeId backendTestsPycache = addDirectory(backendTests, "__pycache__", "backend/tests");
                                               addFile(backendTestsPycache, "test_build_knowledge_db.cpython-313.pyc", "backend/tests/__pycache__");
                                               addFile(backendTests, "test_build_knowledge_db.py", "backend/tests");

                                               // backend/vector_db/
                                               NodeId vectorDb = addDirectory(backend, "vector_db", "backend");
                                               NodeId chromaCollection = addDirectory(vectorDb, "b321327a-fd35-4c07-956a-ca2236673479", "backend/vector_db");
                                               addFile(chromaCollection, "data_level0.bin", "backend/vector_db/b321327a-fd35-4c07-956a-ca2236673479");
                                               addFile(chromaCollection, "header.bin", "backend/vector_db/b321327a-fd35-4c07-956a-ca2236673479");
                                               addFile(chromaCollection, "index_metadata.pickle", "backend/vector_db/b321327a-fd35-4c07-956a-ca2236673479");
                                               addFile(chromaCollection, "length.bin", "backend/vector_db/b321327a-fd35-4c07-956a-ca2236673479");
                                               addFile(chromaCollection, "link_lists.bin", "backend/vector_db/b321327a-fd35-4c07-956a-ca2236673479");
                                               addFile(vectorDb, "chroma.sqlite3", "backend/vector_db");

                                               // --------------------------------------------------
                                               // frontend/
                                               // --------------------------------------------------

                                               NodeId frontend = addDirectory(root, "frontend", "");
                                               addFile(frontend, "eslint.config.js", "frontend");
                                               addFile(frontend, "index.html", "frontend");
                                               addFile(frontend, "package.json", "frontend");
                                               addFile(frontend, "package-lock.json", "frontend");

                                               NodeId frontendPublic = addDirectory(frontend, "public", "frontend");
                                               addFile(frontendPublic, "favicon.svg", "frontend/public");
                                               addFile(frontendPublic, "icons.svg", "frontend/public");

                                               addFile(frontend, "README.md", "frontend");

                                               NodeId frontendSrc = addDirectory(frontend, "src", "frontend");
                                               addFile(frontendSrc, "App.css", "frontend/src");
                                               addFile(frontendSrc, "App.jsx", "frontend/src");

                                               NodeId assets = addDirectory(frontendSrc, "assets", "frontend/src");
                                               addFile(assets, "hero.png", "frontend/src/assets");
                                               addFile(assets, "react.svg", "frontend/src/assets");
                                               addFile(assets, "vite.svg", "frontend/src/assets");

                                               NodeId components = addDirectory(frontendSrc, "components", "frontend/src");
                                               addFile(components, "ChatWindow.jsx", "frontend/src/components");
                                               addFile(components, "MessageBubble.jsx", "frontend/src/components");
                                               addFile(components, "MessageInput.jsx", "frontend/src/components");
                                               addFile(components, "Navbar.jsx", "frontend/src/components");
                                               addFile(components, "ProfileForm.jsx", "frontend/src/components");
                                               addFile(components, "ProtectedRoute.jsx", "frontend/src/components");
                                               addFile(components, "Sidebar.jsx", "frontend/src/components");

                                               NodeId context = addDirectory(frontendSrc, "context", "frontend/src");
                                               addFile(context, "AppContext.jsx", "frontend/src/context");

                                               NodeId hooks = addDirectory(frontendSrc, "hooks", "frontend/src");
                                               addFile(hooks, "useChat.js", "frontend/src/hooks");

                                               addFile(frontendSrc, "index.css", "frontend/src");
                                               addFile(frontendSrc, "main.jsx", "frontend/src");

                                               NodeId pages = addDirectory(frontendSrc, "pages", "frontend/src");
                                               addFile(pages, "Chat.jsx", "frontend/src/pages");
                                               addFile(pages, "Login.jsx", "frontend/src/pages");
                                               addFile(pages, "Register.jsx", "frontend/src/pages");

                                               NodeId frontendServices = addDirectory(frontendSrc, "services", "frontend/src");
                                               addFile(frontendServices, "api.js", "frontend/src/services");
                                               addFile(frontendServices, "auth.js", "frontend/src/services");
                                               addFile(frontendServices, "chat.js", "frontend/src/services");
                                               addFile(frontendServices, "messages.js", "frontend/src/services");

                                               NodeId styles = addDirectory(frontendSrc, "styles", "frontend/src");
                                               addFile(styles, "chat.css", "frontend/src/styles");
                                               addFile(styles, "login.css", "frontend/src/styles");
                                               addFile(styles, "profile.css", "frontend/src/styles");
                                               addFile(styles, "Register.css", "frontend/src/styles");

                                               addFile(frontend, "vite.config.js", "frontend");

                                               // --------------------------------------------------
                                               // IEEE_PAPER/
                                               // --------------------------------------------------

                                               NodeId ieeePaper = addDirectory(root, "IEEE_PAPER", "");
                                               addFile(ieeePaper, "Chat.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "conference_101719.pdf", "IEEE_PAPER");
                                               addFile(ieeePaper, "conference_101719.tex", "IEEE_PAPER");
                                               addFile(ieeePaper, "Episode_tab.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "fig1.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "hybrid_benchmark_flowchart.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "IEEEtran.cls", "IEEE_PAPER");
                                               addFile(ieeePaper, "IEEEtran_HOWTO.pdf", "IEEE_PAPER");
                                               addFile(ieeePaper, "login.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "Long term memory tab.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "Mental Health Assistant Flow Chart.pdf", "IEEE_PAPER");
                                               addFile(ieeePaper, "mood.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "Pattern management tab.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "personal details tab.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "profile story.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "Reflection management tab.png", "IEEE_PAPER");
                                               addFile(ieeePaper, "Registeration.png", "IEEE_PAPER");

                                               // --------------------------------------------------
                                               // notes/
                                               // --------------------------------------------------

                                               NodeId notes = addDirectory(root, "notes", "");
                                               addFile(notes, "citations.txt", "notes");
                                               addFile(notes, "to_add.txt", "notes");

                                               // --------------------------------------------------
                                               // screenshots/
                                               // --------------------------------------------------

                                               NodeId screenshots = addDirectory(root, "screenshots", "");
                                               addFile(screenshots, "Conversation.png", "screenshots");
                                               addFile(screenshots, "Episode_tab.png", "screenshots");
                                               addFile(screenshots, "Login.png", "screenshots");
                                               addFile(screenshots, "Long_term_memory.png", "screenshots");
                                               addFile(screenshots, "Mood.png", "screenshots");
                                               addFile(screenshots, "Patterns.png", "screenshots");
                                               addFile(screenshots, "Personal_details.png", "screenshots");
                                               addFile(screenshots, "Profile.png", "screenshots");
                                               addFile(screenshots, "Register.png", "screenshots");

                                               // --------------------------------------------------
                                               // Root-level files
                                               // --------------------------------------------------

                                               addFile(root, "Flowchart.png", "");
                                               addFile(root, "generate_requirements.py", "");
                                               addFile(root, "INSERT INTO users username.txt", "");
                                               addFile(root, "Knowledge rag reffrences.txt", "");
                                               addFile(root, "Mental Health Assistant Flow Chart.png", "");
                                               addFile(root, "Mental Health Assistant Flow Chart.svg", "");
                                               addFile(root, "package.generated.json", "");
                                               addFile(root, "plan.md", "");
                                               addFile(root, "README.md", "");
                                               addFile(root, "requirements.txt", "");
                                               addFile(root, "run_commands.txt", "");

                                               return graph;
}
