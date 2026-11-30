#pragma once

#include <string>

// Opens url in the OS's default handler (browser for http(s), mail client for mailto:, etc.). No-op if url is empty.
void OpenExternalUrl(const std::string& url);
