#pragma once

// PC implementation of pl::platform helpers (WinHTTP + Win32 clipboard).

#include <string>

namespace pl::platform {

struct HttpResponse {
    std::string body;
    std::string retryAfter;
    int status = 0;

    bool ok() const { return status >= 200 && status < 300; }
};

HttpResponse httpGet(const std::string& url, int timeoutMs);

void setClipboardText(const std::string& text);

} // namespace pl::platform
