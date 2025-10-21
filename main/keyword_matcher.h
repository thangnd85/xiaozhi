/*
 * Keyword Matcher for Esp32
 * Simple keyword-based intent recognition to complement MCP
 */

#pragma once

#include <string>
#include <vector>
#include <map>
#include <functional>

class KeywordMatcher {
public:
    struct Intent {
        std::string name;
        std::vector<std::string> keywords;
        std::function<std::string(const std::string&)> handler;
    };

    KeywordMatcher();
    ~KeywordMatcher() = default;

    // Thêm intent với keywords
    void AddIntent(const std::string& name, 
                   const std::vector<std::string>& keywords,
                   std::function<std::string(const std::string&)> handler);

    // Tìm intent phù hợp nhất với input
    std::string MatchIntent(const std::string& input);

    // Khởi tạo các intent mặc định
    void InitializeDefaultIntents();

private:
    std::vector<Intent> intents_;
    
    // Tính điểm similarity giữa input và keywords
    float CalculateSimilarity(const std::string& input, const std::vector<std::string>& keywords);
    
    // Chuẩn hóa text (chuyển thành chữ thường, loại bỏ dấu câu)
    std::string NormalizeText(const std::string& text);
};
