// Login, registration and account settings.
#pragma once
#include <QString>
#include <functional>

class QWidget;

namespace flaci::gui {

void showLogin(QWidget *parent);
/// Link sent after "forgot password": https://flaci.com/resetPassword?email=…&GUID=…
bool isResetLink(const QString &address);
bool showResetPassword(QWidget *parent, const QString &link = {});
/// `logout` is called after the user has chosen to log out.
void showAccount(QWidget *parent, const std::function<void()> &logout);

} // namespace flaci::gui
