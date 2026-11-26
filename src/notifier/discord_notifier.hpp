#pragma once
#include <string>

#include "notifier/notifier.hpp"

namespace cg {

// DiscordのWebhookに、メッセージと画像を送る(libcurlを使用)。
class DiscordNotifier : public INotifier {
public:
    explicit DiscordNotifier(std::string webhook_url);

    bool send(const Notification& notification, std::string& error) override;

private:
    std::string webhook_url_;  // 秘密情報。ログやエラーメッセージには、絶対に出さない
};

}  // namespace cg
