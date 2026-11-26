#pragma once
#include <string>

namespace cg {

struct Notification {
    std::string message;     // 本文
    std::string image_path;  // 添付する画像のパス(空なら、添付なし)
};

// 通知方法の「共通の形」。Discord以外(メールなど)を足すときも、この形に合わせる。
class INotifier {
public:
    virtual ~INotifier() = default;
    // 送れたら true。失敗したら false を返し、理由を error に入れる。
    // error には、秘密情報(Webhook URLなど)を入れてはいけない。
    virtual bool send(const Notification& notification, std::string& error) = 0;
};

}  // namespace cg
