/*
 * Keyword Matcher Implementation for Esp32
 */

#include "keyword_matcher.h"
#include <esp_log.h>
#include <algorithm>
#include <cctype>
#include <sstream>

#define TAG "KeywordMatcher"

KeywordMatcher::KeywordMatcher() {
    InitializeDefaultIntents();
}

void KeywordMatcher::AddIntent(const std::string& name, 
                              const std::vector<std::string>& keywords,
                              std::function<std::string(const std::string&)> handler) {
    Intent intent;
    intent.name = name;
    intent.keywords = keywords;
    intent.handler = handler;
    intents_.push_back(intent);
    
    ESP_LOGI(TAG, "Added intent: %s with %d keywords", name.c_str(), (int)keywords.size());
}

std::string KeywordMatcher::MatchIntent(const std::string& input) {
    std::string normalized_input = NormalizeText(input);
    ESP_LOGI(TAG, "Matching intent for: '%s'", normalized_input.c_str());
    
    float best_score = 0.0f;
    std::string best_intent = "";
    
    for (const auto& intent : intents_) {
        float score = CalculateSimilarity(normalized_input, intent.keywords);
        ESP_LOGD(TAG, "Intent '%s' score: %.2f", intent.name.c_str(), score);
        
        if (score > best_score) {
            best_score = score;
            best_intent = intent.name;
        }
    }
    
    // Chỉ trả về intent nếu score > 0.3 (30% similarity)
    if (best_score > 0.3f) {
        ESP_LOGI(TAG, "Best match: %s (score: %.2f)", best_intent.c_str(), best_score);
        
        // Tìm và gọi handler
        for (const auto& intent : intents_) {
            if (intent.name == best_intent) {
                return intent.handler(input);
            }
        }
    }
    
    ESP_LOGD(TAG, "No intent matched (best score: %.2f)", best_score);
    return "";
}

float KeywordMatcher::CalculateSimilarity(const std::string& input, const std::vector<std::string>& keywords) {
    float max_score = 0.0f;
    
    for (const auto& keyword : keywords) {
        std::string normalized_keyword = NormalizeText(keyword);
        
        // Kiểm tra exact match
        if (input.find(normalized_keyword) != std::string::npos) {
            float score = (float)normalized_keyword.length() / input.length();
            max_score = std::max(max_score, score);
        }
        
        // Kiểm tra partial match (từng từ)
        std::istringstream input_stream(input);
        std::string word;
        while (input_stream >> word) {
            if (normalized_keyword.find(word) != std::string::npos || 
                word.find(normalized_keyword) != std::string::npos) {
                float score = (float)std::min(word.length(), normalized_keyword.length()) / 
                             std::max(word.length(), normalized_keyword.length());
                max_score = std::max(max_score, score * 0.8f); // Giảm điểm cho partial match
            }
        }
    }
    
    return max_score;
}

std::string KeywordMatcher::NormalizeText(const std::string& text) {
    std::string result = text;
    
    // Chuyển thành chữ thường
    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
    
    // Loại bỏ dấu câu
    result.erase(std::remove_if(result.begin(), result.end(), 
                               [](char c) { return std::ispunct(c); }), result.end());
    
    return result;
}

void KeywordMatcher::InitializeDefaultIntents() {
    // Music play intent
    AddIntent("music_play", 
              {"phát bài", "phát nhạc", "mở bài", "ca bài", "bài nhạc", "nghe nhạc", 
               "bật nhạc", "chơi nhạc", "mở nhạc", "play music", "phát", "nhạc"},
              [](const std::string& input) -> std::string {
                  ESP_LOGI(TAG, "Music play intent triggered: %s", input.c_str());
                  return "MUSIC_PLAY";
              });
    
    // Music stop intent
    AddIntent("music_stop",
              {"dừng nhạc", "tắt nhạc", "stop music", "dừng", "tắt"},
              [](const std::string& input) -> std::string {
                  ESP_LOGI(TAG, "Music stop intent triggered: %s", input.c_str());
                  return "MUSIC_STOP";
              });
    
    // Music pause intent
    AddIntent("music_pause",
              {"tạm dừng", "pause", "dừng tạm"},
              [](const std::string& input) -> std::string {
                  ESP_LOGI(TAG, "Music pause intent triggered: %s", input.c_str());
                  return "MUSIC_PAUSE";
              });
    
    // Music resume intent
    AddIntent("music_resume",
              {"tiếp tục", "resume", "phát tiếp", "tiếp tục phát"},
              [](const std::string& input) -> std::string {
                  ESP_LOGI(TAG, "Music resume intent triggered: %s", input.c_str());
                  return "MUSIC_RESUME";
              });
    
    ESP_LOGI(TAG, "Initialized %d default intents", (int)intents_.size());
}
