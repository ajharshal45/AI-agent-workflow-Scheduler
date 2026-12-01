#pragma once

#include <string>
#include <unordered_map>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <vector>
#include <algorithm>

namespace fs = std::filesystem;

class EnvLoader {
public:
    static void load_env_file(const std::string& filename = ".env") {
        std::vector<fs::path> candidate_paths = {
            fs::path(filename),
            fs::path("..") / filename,
            fs::path(filename + ".local"),
            fs::path("..") / (filename + ".local")
        };

        for (const auto& path : candidate_paths) {
            std::error_code ec;
            if (fs::exists(path, ec) && fs::is_regular_file(path, ec)) {
                std::ifstream file(path);
                if (!file.is_open()) continue;

                std::string line;
                while (std::getline(file, line)) {
                    // Trim leading whitespace
                    size_t first = line.find_first_not_of(" \t\r\n");
                    if (first == std::string::npos) continue;
                    line = line.substr(first);

                    // Skip comment lines
                    if (line.empty() || line[0] == '#') continue;

                    size_t eq_pos = line.find('=');
                    if (eq_pos == std::string::npos) continue;

                    std::string key = line.substr(0, eq_pos);
                    std::string val = line.substr(eq_pos + 1);

                    // Trim key
                    size_t k_last = key.find_last_not_of(" \t\r\n");
                    if (k_last != std::string::npos) {
                        key = key.substr(0, k_last + 1);
                    }

                    // Trim value
                    size_t v_first = val.find_first_not_of(" \t\r\n");
                    if (v_first != std::string::npos) {
                        val = val.substr(v_first);
                        size_t v_last = val.find_last_not_of(" \t\r\n");
                        if (v_last != std::string::npos) {
                            val = val.substr(0, v_last + 1);
                        }
                    } else {
                        val = "";
                    }

                    // Strip surrounding quotes
                    if (val.size() >= 2 && ((val.front() == '"' && val.back() == '"') || (val.front() == '\'' && val.back() == '\''))) {
                        val = val.substr(1, val.size() - 2);
                    }

                    if (!key.empty()) {
                        keys_[key] = val;
#ifdef _WIN32
                        _putenv_s(key.c_str(), val.c_str());
#else
                        setenv(key.c_str(), val.c_str(), 0);
#endif
                    }
                }
                break;
            }
        }
    }

    static bool has(const std::string& key) {
        return !get(key).empty();
    }

    static std::string get(const std::string& key, const std::string& default_val = "") {
        // 1. Check system environment variable
        const char* sys_val = std::getenv(key.c_str());
        if (sys_val && *sys_val) {
            return std::string(sys_val);
        }

        // 2. Check loaded .env keys
        auto it = keys_.find(key);
        if (it != keys_.end() && !it->second.empty()) {
            return it->second;
        }

        return default_val;
    }

    static std::string get_provider_key(const std::string& provider) {
        std::string lower_p = provider;
        std::transform(lower_p.begin(), lower_p.end(), lower_p.begin(), ::tolower);

        if (lower_p == "gemini") {
            return get("GEMINI_API_KEY");
        } else if (lower_p == "openai") {
            return get("OPENAI_API_KEY");
        } else if (lower_p == "anthropic" || lower_p == "claude") {
            return get("ANTHROPIC_API_KEY");
        }
        return get(provider + "_API_KEY");
    }

private:
    inline static std::unordered_map<std::string, std::string> keys_;
};
