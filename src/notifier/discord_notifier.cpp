#include "notifier/discord_notifier.hpp"

#include <cstddef>
#include <utility>

#include <curl/curl.h>
#include <nlohmann/json.hpp>

namespace cg {
namespace {

// libcurlの準備と後片付けを、プログラム全体で1回だけ行う
void ensure_curl_initialized() {
    struct CurlGlobal {
        CurlGlobal() { curl_global_init(CURL_GLOBAL_DEFAULT); }
        ~CurlGlobal() { curl_global_cleanup(); }
    };
    static const CurlGlobal instance;
}

// Discordの返信を捨てる。何も指定しないと、libcurlが、画像のURLを含む返信を画面に出してしまう
std::size_t discard_response(char*, std::size_t size, std::size_t count, void*) { return size * count; }

}  // namespace

DiscordNotifier::DiscordNotifier(std::string webhook_url) : webhook_url_(std::move(webhook_url)) {
    ensure_curl_initialized();
}

bool DiscordNotifier::send(const Notification& notification, std::string& error) {
    CURL* curl = curl_easy_init();
    if (curl == nullptr) {
        error = "curlを初期化できません";
        return false;
    }

    // 本文は JSON(payload_json)、画像は添付ファイルとして送る(multipart形式)
    nlohmann::json payload;
    payload["content"] = notification.message;
    payload["allowed_mentions"]["parse"] = nlohmann::json::array();  // @everyone などを、勝手に鳴らさない
    const std::string payload_text = payload.dump();

    curl_mime* mime = curl_mime_init(curl);
    curl_mimepart* part = curl_mime_addpart(mime);
    curl_mime_name(part, "payload_json");
    curl_mime_data(part, payload_text.c_str(), CURL_ZERO_TERMINATED);
    curl_mime_type(part, "application/json");

    if (!notification.image_path.empty()) {
        part = curl_mime_addpart(mime);
        curl_mime_name(part, "files[0]");
        curl_mime_filedata(part, notification.image_path.c_str());
        curl_mime_filename(part, "snapshot.jpg");
    }

    curl_easy_setopt(curl, CURLOPT_URL, webhook_url_.c_str());
    curl_easy_setopt(curl, CURLOPT_MIMEPOST, mime);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &discard_response);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "camera-guard/1.0.0");

    const CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

    curl_mime_free(mime);
    curl_easy_cleanup(curl);

    // エラー文には、URL(秘密情報)を含めない
    if (res != CURLE_OK) {
        error = std::string("通信エラー: ") + curl_easy_strerror(res);
        return false;
    }
    if (http_code < 200 || http_code >= 300) {
        error = "Discordがエラーを返しました(HTTP " + std::to_string(http_code) + ")";
        return false;
    }
    return true;
}

}  // namespace cg
