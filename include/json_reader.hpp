#ifndef JSON_READER_HPP
#define JSON_READER_HPP

#include "dag.hpp"
#include <string>

// Lightweight reader for workflow JSON and plain text formats
class WorkflowReader {
public:
    // Parses a workflow from either JSON or text format based on file content
    static Workflow read_from_file(const std::string& filepath);

    // Explicit parser for workflow JSON string
    static Workflow parse_json(const std::string& json_content);

    // Explicit parser for plain text format:
    // Line 1: m (workers)
    // Subsequent lines: id duration dep1,dep2,...
    static Workflow parse_text(const std::string& text_content);
};

#endif // JSON_READER_HPP
