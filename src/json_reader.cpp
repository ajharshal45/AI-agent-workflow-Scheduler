#include "json_reader.hpp"
#include <fstream>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <cctype>

namespace {
    // Basic JSON Value representation for our schema
    enum class JsonType { Object, Array, String, Number, Boolean, Null };

    struct JsonValue {
        JsonType type = JsonType::Null;
        std::string str_val;
        double num_val = 0.0;
        bool bool_val = false;
        std::vector<JsonValue> arr_val;
        std::unordered_map<std::string, JsonValue> obj_val;

        bool has(const std::string& key) const {
            return type == JsonType::Object && obj_val.find(key) != obj_val.end();
        }

        const JsonValue& operator[](const std::string& key) const {
            static JsonValue null_v;
            auto it = obj_val.find(key);
            if (it != obj_val.end()) return it->second;
            return null_v;
        }
    };

    class JsonParser {
    public:
        explicit JsonParser(const std::string& src) : src_(src), pos_(0) {}

        JsonValue parse() {
            skip_whitespace();
            return parse_value();
        }

    private:
        const std::string& src_;
        size_t pos_;

        void skip_whitespace() {
            while (pos_ < src_.size()) {
                char c = src_[pos_];
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                    pos_++;
                } else if (c == '/' && pos_ + 1 < src_.size() && src_[pos_ + 1] == '/') {
                    // C++ style line comment support
                    pos_ += 2;
                    while (pos_ < src_.size() && src_[pos_] != '\n') pos_++;
                } else {
                    break;
                }
            }
        }

        char peek() {
            skip_whitespace();
            if (pos_ >= src_.size()) return '\0';
            return src_[pos_];
        }

        char get() {
            skip_whitespace();
            if (pos_ >= src_.size()) return '\0';
            return src_[pos_++];
        }

        JsonValue parse_value() {
            char c = peek();
            if (c == '{') return parse_object();
            if (c == '[') return parse_array();
            if (c == '"') return parse_string();
            if (c == '-' || std::isdigit(c)) return parse_number();
            if (c == 't' || c == 'f') return parse_boolean();
            if (c == 'n') return parse_null();
            throw std::runtime_error(std::string("Unexpected character in JSON: '") + c + "' at position " + std::to_string(pos_));
        }

        JsonValue parse_object() {
            JsonValue val;
            val.type = JsonType::Object;
            get(); // Consume '{'

            skip_whitespace();
            if (peek() == '}') {
                get();
                return val;
            }

            while (true) {
                skip_whitespace();
                if (peek() != '"') {
                    throw std::runtime_error("Expected string key in JSON object at pos " + std::to_string(pos_));
                }
                JsonValue key = parse_string();
                skip_whitespace();
                if (get() != ':') {
                    throw std::runtime_error("Expected ':' after key in JSON object at pos " + std::to_string(pos_));
                }
                JsonValue member_val = parse_value();
                val.obj_val[key.str_val] = member_val;

                skip_whitespace();
                char next_c = get();
                if (next_c == '}') {
                    break;
                } else if (next_c == ',') {
                    continue;
                } else {
                    throw std::runtime_error("Expected ',' or '}' in JSON object at pos " + std::to_string(pos_));
                }
            }
            return val;
        }

        JsonValue parse_array() {
            JsonValue val;
            val.type = JsonType::Array;
            get(); // Consume '['

            skip_whitespace();
            if (peek() == ']') {
                get();
                return val;
            }

            while (true) {
                val.arr_val.push_back(parse_value());
                skip_whitespace();
                char next_c = get();
                if (next_c == ']') {
                    break;
                } else if (next_c == ',') {
                    continue;
                } else {
                    throw std::runtime_error("Expected ',' or ']' in JSON array at pos " + std::to_string(pos_));
                }
            }
            return val;
        }

        JsonValue parse_string() {
            JsonValue val;
            val.type = JsonType::String;
            get(); // Consume opening '"'

            std::string s;
            while (pos_ < src_.size()) {
                char c = src_[pos_++];
                if (c == '"') {
                    val.str_val = s;
                    return val;
                } else if (c == '\\' && pos_ < src_.size()) {
                    char esc = src_[pos_++];
                    if (esc == '"') s += '"';
                    else if (esc == '\\') s += '\\';
                    else if (esc == '/') s += '/';
                    else if (esc == 'b') s += '\b';
                    else if (esc == 'f') s += '\f';
                    else if (esc == 'n') s += '\n';
                    else if (esc == 'r') s += '\r';
                    else if (esc == 't') s += '\t';
                    else s += esc;
                } else {
                    s += c;
                }
            }
            throw std::runtime_error("Unterminated string in JSON");
        }

        JsonValue parse_number() {
            JsonValue val;
            val.type = JsonType::Number;
            size_t start = pos_;
            if (src_[pos_] == '-') pos_++;
            while (pos_ < src_.size() && (std::isdigit(src_[pos_]) || src_[pos_] == '.' || src_[pos_] == 'e' || src_[pos_] == 'E' || src_[pos_] == '+' || src_[pos_] == '-')) {
                pos_++;
            }
            std::string num_str = src_.substr(start, pos_ - start);
            val.num_val = std::stod(num_str);
            return val;
        }

        JsonValue parse_boolean() {
            JsonValue val;
            val.type = JsonType::Boolean;
            if (src_.substr(pos_, 4) == "true") {
                pos_ += 4;
                val.bool_val = true;
            } else if (src_.substr(pos_, 5) == "false") {
                pos_ += 5;
                val.bool_val = false;
            } else {
                throw std::runtime_error("Invalid boolean literal at pos " + std::to_string(pos_));
            }
            return val;
        }

        JsonValue parse_null() {
            JsonValue val;
            val.type = JsonType::Null;
            if (src_.substr(pos_, 4) == "null") {
                pos_ += 4;
            } else {
                throw std::runtime_error("Invalid null literal at pos " + std::to_string(pos_));
            }
            return val;
        }
    };
}

Workflow WorkflowReader::parse_json(const std::string& json_content) {
    JsonParser parser(json_content);
    JsonValue root = parser.parse();

    if (root.type != JsonType::Object) {
        throw std::runtime_error("Root of workflow JSON must be an object");
    }

    Workflow wf;
    wf.workflow_id = (root.has("workflow_id") && root["workflow_id"].type == JsonType::String && !root["workflow_id"].str_val.empty())
                     ? root["workflow_id"].str_val : "workflow";
    wf.name = (root.has("name") && root["name"].type == JsonType::String && !root["name"].str_val.empty())
              ? root["name"].str_val : wf.workflow_id;
    wf.number_of_workers = (root.has("number_of_workers") && root["number_of_workers"].type == JsonType::Number)
                           ? static_cast<int>(root["number_of_workers"].num_val) : 1;
    if (wf.number_of_workers < 1) wf.number_of_workers = 1;

    if (root.has("k_llm_slots") && root["k_llm_slots"].type == JsonType::Number) {
        wf.k_llm_slots = static_cast<int>(root["k_llm_slots"].num_val);
    } else {
        wf.k_llm_slots = std::nullopt;
    }

    const JsonValue& tasks_arr = root["tasks"];
    if (tasks_arr.type == JsonType::Array) {
        int order = 0;
        for (const auto& item : tasks_arr.arr_val) {
            if (item.type != JsonType::Object) continue;
            Task t;
            t.task_id = (item.has("task_id") && item["task_id"].type == JsonType::String) ? item["task_id"].str_val : "";
            t.name = (item.has("name") && item["name"].type == JsonType::String && !item["name"].str_val.empty()) ? item["name"].str_val : t.task_id;
            t.duration = (item.has("duration") && item["duration"].type == JsonType::Number) ? item["duration"].num_val : 1.0;
            t.priority = (item.has("priority") && item["priority"].type == JsonType::Number) ? static_cast<int>(item["priority"].num_val) : 0;
            t.task_type = (item.has("task_type") && item["task_type"].type == JsonType::String) ? item["task_type"].str_val : "compute";
            t.uses_llm = (item.has("uses_llm") && item["uses_llm"].type == JsonType::Boolean) ? item["uses_llm"].bool_val : false;
            t.input_order = order++;

            const JsonValue& deps_arr = item["dependencies"];
            if (deps_arr.type == JsonType::Array) {
                for (const auto& dep : deps_arr.arr_val) {
                    if (!dep.str_val.empty()) {
                        t.dependencies.push_back(dep.str_val);
                    }
                }
            }
            wf.tasks.push_back(t);
        }
    }

    return wf;
}

Workflow WorkflowReader::parse_text(const std::string& text_content) {
    Workflow wf;
    wf.workflow_id = "text_workflow";
    wf.name = "Text Input Workflow";

    std::istringstream iss(text_content);
    std::string line;
    bool workers_read = false;
    int order = 0;

    while (std::getline(iss, line)) {
        // Strip carriage returns and leading/trailing whitespace
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        size_t start = 0;
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) {
            start++;
        }
        if (start >= line.size() || line[start] == '#') {
            continue; // Skip comments and empty lines
        }
        std::string trimmed = line.substr(start);

        if (!workers_read) {
            // Line 1 is 'm' (worker count)
            std::istringstream line_stream(trimmed);
            line_stream >> wf.number_of_workers;
            workers_read = true;
        } else {
            // Task line: id duration [dep1,dep2,...]
            std::istringstream line_stream(trimmed);
            Task t;
            std::string id_str, dur_str, deps_str;
            line_stream >> id_str >> dur_str;
            t.task_id = id_str;
            t.name = id_str;
            t.duration = std::stod(dur_str);
            t.input_order = order++;

            if (line_stream >> deps_str) {
                // Parse comma-separated dependencies
                std::stringstream dep_ss(deps_str);
                std::string dep_item;
                while (std::getline(dep_ss, dep_item, ',')) {
                    // Trim dep_item
                    size_t s = 0;
                    while (s < dep_item.size() && (dep_item[s] == ' ' || dep_item[s] == '\t')) s++;
                    while (dep_item.size() > s && (dep_item.back() == ' ' || dep_item.back() == '\t')) dep_item.pop_back();
                    std::string clean_dep = dep_item.substr(s);
                    if (!clean_dep.empty() && clean_dep != "-") {
                        t.dependencies.push_back(clean_dep);
                    }
                }
            }
            wf.tasks.push_back(t);
        }
    }

    return wf;
}

Workflow WorkflowReader::read_from_file(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        throw std::runtime_error("Could not open file: " + filepath);
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();

    // Determine whether content is JSON or simple text
    size_t i = 0;
    while (i < content.size() && std::isspace(static_cast<unsigned char>(content[i]))) {
        i++;
    }
    if (i < content.size() && content[i] == '{') {
        return parse_json(content);
    } else {
        return parse_text(content);
    }
}
