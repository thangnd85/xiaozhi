/*
 * MCP Server Implementation - Simplified Version
 * Reference: https://modelcontextprotocol.io/specification/2024-11-05
 */

#include "mcp_server.h"
#include <esp_log.h>
#include <esp_app_desc.h>
#include <algorithm>
#include <cstring>
#include <esp_pthread.h>

#include "application.h"
#include "display.h"
#include "oled_display.h"
#include "board.h"
#include "settings.h"
#include "lvgl_theme.h"
#include "lvgl_display.h"
#include "esp32_music.h"

#define TAG "MCP"

McpServer::McpServer()
{
}

McpServer::~McpServer()
{
    for (auto tool : tools_)
    {
        delete tool;
    }
    tools_.clear();
}

void McpServer::AddCommonTools()
{
    ESP_LOGI(TAG, "=== Starting AddCommonTools ===");
    
    // Get board and music instances
    auto& board = Board::GetInstance();
    auto music = board.GetMusic();
    
    if (!music) {
        ESP_LOGW(TAG, "Music service not available");
        return;
    }
    
    // Basic music control tools
    AddTool("self.music.play_song",
            "Phát nhạc từ server. Gọi tool này ngay sau khi nói sẽ phát nhạc.\n"
            "Từ khóa: 'phát nhạc', 'mở nhạc', 'chơi nhạc', 'nghe nhạc'.\n"
            "Ví dụ: 'phát bài Vì Yêu', 'mở nhạc vui vẻ'.",
            PropertyList({
                Property("song_name", kPropertyTypeString)
            }),
            [music](const PropertyList &properties) -> ReturnValue
            {
                auto song_name = properties["song_name"].value<std::string>();
                ESP_LOGI(TAG, "Playing song: %s", song_name.c_str());
                
                if (!music) {
                    return "{\"success\": false, \"message\": \"Music service not available\"}";
                }
                
                // Gọi server để tìm và phát nhạc
                std::string result = music->Download(song_name, "", "");
                return "{\"success\": true, \"message\": \"Đang phát '" + song_name + "'\"}";
            });
    
    AddTool("self.music.pause",
            "Tạm dừng nhạc đang phát.",
            PropertyList(std::vector<Property>{}),
            [music](const PropertyList &properties) -> ReturnValue
            {
                ESP_LOGI(TAG, "Pausing music");
                if (!music) {
                    return "{\"success\": false, \"message\": \"Music service not available\"}";
                }
                
                music->PauseMusic();
                return "{\"success\": true, \"message\": \"Đã tạm dừng nhạc\"}";
            });
    
    AddTool("self.music.resume",
            "Tiếp tục phát nhạc đã tạm dừng.",
            PropertyList(std::vector<Property>{}),
            [music](const PropertyList &properties) -> ReturnValue
            {
                ESP_LOGI(TAG, "Resuming music");
                if (!music) {
                    return "{\"success\": false, \"message\": \"Music service not available\"}";
                }
                
                music->ResumeMusic();
                return "{\"success\": true, \"message\": \"Đã tiếp tục phát nhạc\"}";
            });
    
    AddTool("self.music.stop",
            "Dừng hoàn toàn nhạc đang phát.",
            PropertyList(std::vector<Property>{}),
            [music](const PropertyList &properties) -> ReturnValue
            {
                ESP_LOGI(TAG, "Stopping music");
                if (!music) {
                    return "{\"success\": false, \"message\": \"Music service not available\"}";
                }
                
                music->StopStreaming();
                return "{\"success\": true, \"message\": \"Đã dừng nhạc\"}";
            });
    
    AddTool("self.music.set_display_mode",
            "Đặt chế độ hiển thị khi phát nhạc.\n"
            "Các chế độ: 'spectrum' (phổ tần) hoặc 'lyrics' (lời bài hát).",
            PropertyList({
                Property("mode", kPropertyTypeString)
            }),
            [music](const PropertyList &properties) -> ReturnValue
            {
                auto mode_str = properties["mode"].value<std::string>();
                std::transform(mode_str.begin(), mode_str.end(), mode_str.begin(), ::tolower);
                
                if (mode_str == "spectrum" || mode_str == "phổ tần") {
                    auto esp32_music = static_cast<Esp32Music*>(music);
                    esp32_music->SetDisplayMode(Esp32Music::DisplayMode::kSpectrum);
                    return "{\"success\": true, \"message\": \"Đã chuyển sang chế độ hiển thị phổ tần\"}";
                } else if (mode_str == "lyrics" || mode_str == "lời bài hát") {
                    auto esp32_music = static_cast<Esp32Music*>(music);
                    esp32_music->SetDisplayMode(Esp32Music::DisplayMode::kLyrics);
                    return "{\"success\": true, \"message\": \"Đã chuyển sang chế độ hiển thị lời bài hát\"}";
                } else {
                    return "{\"success\": false, \"message\": \"Chế độ không hợp lệ. Sử dụng 'spectrum' hoặc 'lyrics'\"}";
                }
            });
    
    ESP_LOGI(TAG, "Basic music tools added: play_song, pause, resume, stop, set_display_mode");
}

void McpServer::AddUserOnlyTools()
{
    // User-only tools can be added here if needed
}

void McpServer::AddTool(McpTool* tool)
{
    tools_.push_back(tool);
}

void McpServer::AddTool(const std::string& name, const std::string& description, const PropertyList& properties, std::function<ReturnValue(const PropertyList&)> callback)
{
    auto tool = new McpTool(name, description, properties, callback);
    tools_.push_back(tool);
}

void McpServer::AddUserOnlyTool(const std::string& name, const std::string& description, const PropertyList& properties, std::function<ReturnValue(const PropertyList&)> callback)
{
    auto tool = new McpTool(name, description, properties, callback);
    tool->SetUserOnly(true);
    tools_.push_back(tool);
}

void McpServer::ParseMessage(const cJSON* json)
{
    if (!json) return;
    
    cJSON* id = cJSON_GetObjectItem(json, "id");
    cJSON* method = cJSON_GetObjectItem(json, "method");
    
    if (!cJSON_IsString(method)) return;
    
    std::string method_str = method->valuestring;
    int request_id = cJSON_IsNumber(id) ? (int)id->valuedouble : 1;
    
    if (method_str == "tools/list") {
        cJSON* params = cJSON_GetObjectItem(json, "params");
        std::string cursor = "";
        bool list_user_only = false;
        
        if (cJSON_IsObject(params)) {
            cJSON* cursor_item = cJSON_GetObjectItem(params, "cursor");
            if (cJSON_IsString(cursor_item)) {
                cursor = cursor_item->valuestring;
            }
            cJSON* user_only = cJSON_GetObjectItem(params, "userOnly");
            if (cJSON_IsBool(user_only)) {
                list_user_only = cJSON_IsTrue(user_only);
            }
        }
        
        GetToolsList(request_id, cursor, list_user_only);
    }
    else if (method_str == "tools/call") {
        cJSON* params = cJSON_GetObjectItem(json, "params");
        if (cJSON_IsObject(params)) {
            cJSON* name = cJSON_GetObjectItem(params, "name");
            cJSON* arguments = cJSON_GetObjectItem(params, "arguments");
            
            if (cJSON_IsString(name)) {
                DoToolCall(request_id, name->valuestring, arguments);
            }
        }
    }
}

void McpServer::ParseMessage(const std::string& message)
{
    cJSON* json = cJSON_Parse(message.c_str());
    if (json) {
        ParseMessage(json);
        cJSON_Delete(json);
    }
}

void McpServer::GetToolsList(int id, const std::string& cursor, bool list_user_only_tools)
{
    cJSON* tools_array = cJSON_CreateArray();
    
    for (auto tool : tools_) {
        if (list_user_only_tools && !tool->IsUserOnly()) continue;
        if (!list_user_only_tools && tool->IsUserOnly()) continue;
        
        cJSON* tool_json = cJSON_CreateObject();
        cJSON_AddStringToObject(tool_json, "name", tool->GetName().c_str());
        cJSON_AddStringToObject(tool_json, "description", tool->GetDescription().c_str());
        
        // Convert PropertyList to JSON schema
        cJSON* input_schema = cJSON_CreateObject();
        cJSON_AddStringToObject(input_schema, "type", "object");
        
        cJSON* properties = cJSON_CreateObject();
        cJSON* required = cJSON_CreateArray();
        
        for (const auto& prop : tool->GetProperties().GetProperties()) {
            cJSON* prop_json = cJSON_CreateObject();
            cJSON_AddStringToObject(prop_json, "type", prop.type.c_str());
            cJSON_AddStringToObject(prop_json, "description", prop.description.c_str());
            cJSON_AddItemToObject(properties, prop.name.c_str(), prop_json);
            
            if (prop.required) {
                cJSON_AddItemToArray(required, cJSON_CreateString(prop.name.c_str()));
            }
        }
        
        cJSON_AddItemToObject(input_schema, "properties", properties);
        cJSON_AddItemToObject(input_schema, "required", required);
        cJSON_AddItemToObject(tool_json, "inputSchema", input_schema);
        
        cJSON_AddItemToArray(tools_array, tool_json);
    }
    
    cJSON* result = cJSON_CreateObject();
    cJSON_AddItemToObject(result, "tools", tools_array);
    
    std::string result_str = cJSON_PrintUnformatted(result);
    cJSON_Delete(result);
    
    ReplyResult(id, result_str);
}

void McpServer::DoToolCall(int id, const std::string& tool_name, const cJSON* tool_arguments)
{
    ESP_LOGI(TAG, "Tool call: %s", tool_name.c_str());
    
    // Find the tool
    McpTool* tool = nullptr;
    for (auto t : tools_) {
        if (t->GetName() == tool_name) {
            tool = t;
            break;
        }
    }
    
    if (!tool) {
        ReplyError(id, "Tool not found: " + tool_name);
        return;
    }
    
    // Convert JSON arguments to PropertyList
    PropertyList properties;
    if (cJSON_IsObject(tool_arguments)) {
        cJSON* item = tool_arguments->child;
        while (item) {
            if (cJSON_IsString(item)) {
                properties.AddProperty(Property(item->string, kPropertyTypeString, item->valuestring));
            } else if (cJSON_IsNumber(item)) {
                properties.AddProperty(Property(item->string, kPropertyTypeInteger, std::to_string((int)item->valuedouble)));
            } else if (cJSON_IsBool(item)) {
                properties.AddProperty(Property(item->string, kPropertyTypeBoolean, cJSON_IsTrue(item) ? "true" : "false"));
            }
            item = item->next;
        }
    }
    
    // Execute the tool
    try {
        auto result = tool->Execute(properties);
        std::string result_str;
        
        if (std::holds_alternative<std::string>(result)) {
            result_str = std::get<std::string>(result);
        } else if (std::holds_alternative<cJSON*>(result)) {
            result_str = cJSON_PrintUnformatted(std::get<cJSON*>(result));
        } else {
            result_str = "{\"success\": true}";
        }
        
        ReplyResult(id, result_str);
    } catch (const std::exception& e) {
        ReplyError(id, "Tool execution failed: " + std::string(e.what()));
    }
}

void McpServer::ReplyResult(int id, const std::string& result)
{
    cJSON* response = cJSON_CreateObject();
    cJSON_AddStringToObject(response, "jsonrpc", "2.0");
    cJSON_AddNumberToObject(response, "id", id);
    cJSON_AddStringToObject(response, "result", result.c_str());
    
    std::string response_str = cJSON_PrintUnformatted(response);
    cJSON_Delete(response);
    
    ESP_LOGI(TAG, "MCP Response: %s", response_str.c_str());
}

void McpServer::ReplyError(int id, const std::string& message)
{
    cJSON* response = cJSON_CreateObject();
    cJSON_AddStringToObject(response, "jsonrpc", "2.0");
    cJSON_AddNumberToObject(response, "id", id);
    
    cJSON* error = cJSON_CreateObject();
    cJSON_AddNumberToObject(error, "code", -32603);
    cJSON_AddStringToObject(error, "message", message.c_str());
    cJSON_AddItemToObject(response, "error", error);
    
    std::string response_str = cJSON_PrintUnformatted(response);
    cJSON_Delete(response);
    
    ESP_LOGE(TAG, "MCP Error: %s", response_str.c_str());
}
