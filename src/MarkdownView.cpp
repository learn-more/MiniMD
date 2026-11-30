#include "MarkdownView.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <cstdio>
#include <cstdlib>

#include "PlatformUtil.h"
#include "Version.h"
#include "imgui_rich_md/rich_md.h"

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <Windows.h>
    #include <shellapi.h>
    #include <shlobj.h>
#elif defined(__linux__)
    #include <sys/stat.h>
    #include <climits>
    #if defined(DEBUG)
        #include <unistd.h>
    #endif
#endif

namespace
{
    const char kReleasesUrl[] = "https://github.com/learn-more/MiniMD/releases";

    const char kAboutHeader[] =
        "# MiniMD\n"
        "A lightweight markdown viewer built with **Dear ImGui**.\n\n"
        "Version " MINIMD_VERSION "\n\n"
        "[https://learn-more.github.io/MiniMD/](https://learn-more.github.io/MiniMD/)\n\n"
        "by [Mark Jansen](https://github.com/learn-more)\n\n";

    // Kept in sync with vendor/README.md's third-party list.
    const char kAboutLibraries[] =
        "## Third-party libraries\n"
        "- [Dear ImGui](https://github.com/ocornut/imgui)\n"
        "- [GLFW](https://github.com/glfw/glfw)\n"
        "- [imgui_rich_md](https://github.com/pthom/imgui_rich_md)\n"
        "- [MD4C](https://github.com/mity/md4c)\n"
        "- [stb_image](https://github.com/nothings/stb)\n\n";

    // Per-user config directory, created if missing: %APPDATA%\MiniMD on Windows, $XDG_CONFIG_HOME/minimd (or ~/.config/minimd) on Linux. Empty if
    // it can't be determined - callers treat that as "persistence unavailable, carry on without it" rather than an error.
    std::string GetConfigDir()
    {
#if defined(_WIN32)
        const char* appdata = std::getenv("APPDATA");
        if (!appdata || !*appdata)
            return {};
        std::string dir = std::string(appdata) + "\\MiniMD";
        CreateDirectoryA(dir.c_str(), nullptr); // ignore failure - already existing is fine
        return dir;
#elif defined(__linux__)
        std::string base;
        const char* xdg = std::getenv("XDG_CONFIG_HOME");
        if (xdg && *xdg)
        {
            base = xdg;
        }
        else
        {
            const char* home = std::getenv("HOME");
            if (!home || !*home)
                return {};
            base = std::string(home) + "/.config";
        }
        mkdir(base.c_str(), 0755);
        std::string dir = base + "/minimd";
        mkdir(dir.c_str(), 0755);
        return dir;
#else
        return {};
#endif
    }

    std::string GetRecentFilesPath()
    {
        std::string dir = GetConfigDir();
        return dir.empty() ? std::string() : dir + "/recent.txt";
    }

    // Recent-files entries are stored as absolute paths so they still resolve on a later run regardless of what the process's working directory
    // happens to be at that point.
    std::string ToAbsolutePath(const std::string& path)
    {
#if defined(_WIN32)
        char buf[MAX_PATH];
        DWORD len = GetFullPathNameA(path.c_str(), MAX_PATH, buf, nullptr);
        return (len == 0 || len >= MAX_PATH) ? path : std::string(buf, len);
#elif defined(__linux__)
        char buf[PATH_MAX];
        char* r = realpath(path.c_str(), buf);
        return r ? std::string(buf) : path;
#else
        return path;
#endif
    }
}

#if defined(DEBUG)
namespace
{
    // Directory containing the running executable - used to find testdata/ regardless of the process's current working directory (which differs
    // depending on whether it was launched via the VS debugger, double-clicked from bin/<cfg>/MiniMD/, or run from a shell elsewhere).
    std::string GetExecutableDir()
    {
#if defined(_WIN32)
        char buf[MAX_PATH];
        DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
        if (len == 0 || len == MAX_PATH)
            return {};
        std::string path(buf, len);
#elif defined(__linux__)
        char buf[4096];
        ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (len <= 0)
            return {};
        std::string path(buf, static_cast<size_t>(len));
#else
        std::string path;
#endif
        size_t slash = path.find_last_of("\\/");
        return slash == std::string::npos ? std::string() : path.substr(0, slash);
    }

    // The exe always lands at <repo_root>/bin/<cfg>-<system>-<arch>/MiniMD/ (see src/premake5.lua's targetdir), so this fixed number of ".." hops
    // reaches testdata/ regardless of machine or launch method.
    std::string GetTestDataDir()
    {
        std::string exeDir = GetExecutableDir();
        return exeDir.empty() ? std::string() : exeDir + "/../../../testdata";
    }
}
#endif

MarkdownView::MarkdownView()
{
    LoadRecentFiles();
}

MarkdownView::~MarkdownView()
{
    if (m_richCtx)
        RichMd::DestroyContext(m_richCtx);
}

void MarkdownView::SetFonts(const FontSet& fonts)
{
    // The rest of the frame (menus, dialogs) uses the body font too, not just the document.
    ImGui::GetIO().FontDefault = fonts.regular;

    RichMd::HostServices host;
    // The fonts come from main.cpp, so what rich_md reads is an image path OnImage already resolved.
    host.ReadAsset = [](const std::string& path) -> RichMd::AssetBytes
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
            return std::nullopt;
        return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    };
    RichMd::SetHostServices(host);

    RichMd::MarkdownOptions options;
    options.fontOptions.regularSize = 18.0f;
    const float factors[6] = { 36 / 18.f, 30 / 18.f, 26 / 18.f, 24 / 18.f, 20 / 18.f, 19 / 18.f };
    std::copy(factors, factors + 6, options.fontOptions.headerSizeFactors);
    options.fontOptions.regularFont = fonts.regular;
    options.fontOptions.boldFont = fonts.bold;
    options.fontOptions.italicFont = fonts.italic;
    options.fontOptions.boldItalicFont = fonts.boldItalic;
    options.fontOptions.codeFont = fonts.mono;
    // Consolas looks bigger than Segoe UI at the same pixel size.
    options.fontOptions.codeSizeFactor = 15 / 18.f;
    options.superscripts = options.subscripts = options.highlight = true;
    options.foldableHeadings = true;
    options.callbacks.OnOpenLink = [](std::string url) { OpenExternalUrl(url); };
    // rich_md's menu opens over the text, where MiniMD's own can't, so it carries MiniMD's items too.
    options.callbacks.OnContextMenu = [this] { RenderMenuItems(); };
    // rich_md caches images by the string it gets here, so a resolved path keeps img.png of two folders apart.
    // ponytail: the cache only grows, textures of earlier documents live until the context dies.
    options.callbacks.OnImage = [this](const std::string& href)
    {
        return RichMd::OnImage_Default(RichMd::IsWebUrl(href) ? href : ResolveImagePath(href));
    };
    m_richCtx = RichMd::CreateContext(options);
}

// The href is relative to the loaded file, not to the process's working directory. references (the common case) need resolving
std::string MarkdownView::ResolveImagePath(const std::string& href) const
{
    bool isAbsolute = !href.empty() &&
        (href[0] == '/' || href[0] == '\\' || (href.size() > 1 && href[1] == ':'));
    if (isAbsolute || m_currentDir.empty())
        return href;
    return m_currentDir + "/" + href;
}

void MarkdownView::LoadFile(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        m_markdownText = "**Error:** could not open file `" + path + "`";
        m_currentPath.clear();
        m_currentDir.clear();
        m_scrollToTop = true;
        return;
    }

    std::ostringstream ss;
    ss << file.rdbuf();
    m_markdownText = ss.str();

    // Strip UTF-8 BOM - otherwise it sits before the first "#" and stops the heading rule from matching.
    if (m_markdownText.compare(0, 3, "\xEF\xBB\xBF") == 0)
        m_markdownText.erase(0, 3);

    m_currentPath = path;
    size_t slash = path.find_last_of("\\/");
    m_currentDir = slash == std::string::npos ? std::string() : path.substr(0, slash);
    AddRecentFile(path);

    m_scrollToTop = true;
}

void MarkdownView::LoadDefaultSample()
{
    m_currentDir.clear();
    m_markdownText =
        "# MiniMD\n\n"
        "A lightweight markdown viewer built with **Dear ImGui**.\n\n"
        "## Getting started\n\n"
        "1. Drag and drop a `.md` file onto this window\n"
        "2. Or pass a file path as a command-line argument\n"
        "3. Or right-click > Recent Files to reopen one\n\n"
        "### Supported\n\n"
        "Feature (what's supported) | Works\n"
        "---|---\n"
        "Headings + **bold**/*italic* | yes\n"
        "Ordered / unordered lists | yes\n"
        "Blockquotes | yes\n"
        "Strikethrough + underline | yes\n"
        "Superscript / subscript / highlight | yes\n"
        "Inline code spans | yes\n"
        "Tables (this one) | yes\n"
        "Local images | yes\n\n"
        "See right-click > Help > About for project links and full credits.\n";
    m_currentPath.clear();
    m_scrollToTop = true;
}

void MarkdownView::LoadRecentFiles()
{
    m_recentFiles.clear();
    std::string path = GetRecentFilesPath();
    if (path.empty())
        return;

    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line))
    {
        if (!line.empty())
            m_recentFiles.push_back(line);
    }
}

void MarkdownView::SaveRecentFiles() const
{
    std::string path = GetRecentFilesPath();
    if (path.empty())
        return;

    std::ofstream f(path, std::ios::trunc);
    for (const std::string& p : m_recentFiles)
        f << p << '\n';
}

void MarkdownView::AddRecentFile(const std::string& path)
{
    std::string abs = ToAbsolutePath(path);
    m_recentFiles.erase(std::remove(m_recentFiles.begin(), m_recentFiles.end(), abs), m_recentFiles.end());
    m_recentFiles.insert(m_recentFiles.begin(), abs);
    if (m_recentFiles.size() > kMaxRecentFiles)
        m_recentFiles.resize(kMaxRecentFiles);
    SaveRecentFiles();
}

void MarkdownView::ZoomIn()
{
    m_fontScale = m_fontScale + 0.1f > 3.0f ? 3.0f : m_fontScale + 0.1f;
}

void MarkdownView::ZoomOut()
{
    m_fontScale = m_fontScale - 0.1f < 0.5f ? 0.5f : m_fontScale - 0.1f;
}

void MarkdownView::ResetZoom()
{
    m_fontScale = 1.0f;
}

void MarkdownView::UpdateZoomInput()
{
    if (ImGui::IsAnyItemActive())
        return; // don't fire while e.g. a dialog button/field has focus

    ImGuiIO& io = ImGui::GetIO();
    if (!io.KeyCtrl)
        return;

    if (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd))
        ZoomIn();
    if (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract))
        ZoomOut();
    if (ImGui::IsKeyPressed(ImGuiKey_0))
        ResetZoom();
}


#if defined(_WIN32)
void MarkdownView::RegisterFileAssociation()
{
    char exePathBuf[MAX_PATH];
    DWORD len = GetModuleFileNameA(nullptr, exePathBuf, MAX_PATH);
    if (len == 0 || len == MAX_PATH)
    {
        m_registerErrorMessage = "Could not determine MiniMD.exe's own path.";
        m_showRegisterErrorDialog = true;
        return;
    }
    std::string exePath(exePathBuf, len);

    auto setValue = [](HKEY root, const std::string& subKey, const char* valueName, const std::string& value) -> bool
    {
        HKEY key;
        if (RegCreateKeyExA(root, subKey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
            return false;
        LONG result = RegSetValueExA(key, valueName, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>(value.size() + 1));
        RegCloseKey(key);
        return result == ERROR_SUCCESS;
    };

    // Per-user registration under HKCU\Software\Classes - no admin rights needed, unlike HKCR/HKLM. We register a ProgID and add it to .md's "Open
    // With" list rather than overwriting .md's default association outright: Windows 8+ hash-protects the actual default (UserChoice) against being
    // set programmatically, so the user still confirms it via Explorer's "Open with" or Settings > Default apps - this just makes MiniMD show up
    // there as a choice.
    const std::string progId = "Software\\Classes\\MiniMD.md";
    const std::string command = "\"" + exePath + "\" \"%1\"";

    bool ok = true;
    if (!setValue(HKEY_CURRENT_USER, progId, nullptr, "MiniMD Markdown Document"))
        ok = false;
    if (!setValue(HKEY_CURRENT_USER, progId + "\\DefaultIcon", nullptr, exePath + ",0"))
        ok = false;
    if (!setValue(HKEY_CURRENT_USER, progId + "\\shell\\open\\command", nullptr, command))
        ok = false;
    if (!setValue(HKEY_CURRENT_USER, "Software\\Classes\\.md\\OpenWithProgids", "MiniMD.md", ""))
        ok = false;

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);

    if (ok)
    {
        m_showRegisterSuccessDialog = true;
    }
    else
    {
        m_registerErrorMessage = "Registration only partially succeeded - see debug output for details.";
        m_showRegisterErrorDialog = true;
    }
}

bool MarkdownView::IsFileAssociationRegistered() const
{
    HKEY key;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Classes\\MiniMD.md", 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    RegCloseKey(key);
    return true;
}

void MarkdownView::UnregisterFileAssociation()
{
    // Mirror image of RegisterFileAssociation(): drop the ProgID (and everything under it) plus its entry in .md's "Open With" list. Doesn't touch
    // OpenWithProgids itself since other apps may have their own entries there.
    RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\Classes\\MiniMD.md");

    HKEY key;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Classes\\.md\\OpenWithProgids", 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS)
    {
        RegDeleteValueA(key, "MiniMD.md");
        RegCloseKey(key);
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}
#endif

std::string MarkdownView::GetWindowTitle() const
{
    return m_currentPath.empty() ? "MiniMD - Markdown Viewer" : "MiniMD - " + m_currentPath;
}

void MarkdownView::RenderContextMenu()
{
    if (ImGui::BeginPopupContextWindow("ContextMenu"))
    {
        RenderMenuItems();
        ImGui::EndPopup();
    }
    RenderDialogs();
}

void MarkdownView::RenderMenuItems()
{
    if (ImGui::MenuItem("Reload", nullptr, false, !m_currentPath.empty()))
        LoadFile(m_currentPath);

    if (ImGui::BeginMenu("Recent Files", !m_recentFiles.empty()))
    {
        for (size_t i = 0; i < m_recentFiles.size(); ++i)
        {
            const std::string& full = m_recentFiles[i];
            size_t slash = full.find_last_of("\\/");
            std::string filename = slash == std::string::npos ? full : full.substr(slash + 1);
            std::string label = filename + "##recent" + std::to_string(i);

            if (ImGui::MenuItem(label.c_str()))
                LoadFile(full);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", full.c_str());
        }

        ImGui::Separator();
        if (ImGui::MenuItem("Clear Recent Files"))
        {
            m_recentFiles.clear();
            SaveRecentFiles();
        }
        ImGui::EndMenu();
    }

    ImGui::Separator();

    if (ImGui::BeginMenu("View"))
    {
        char zoomLabel[32];
        std::snprintf(zoomLabel, sizeof(zoomLabel), "Zoom: %d%%", (int)(m_fontScale * 100.0f + 0.5f));
        ImGui::TextDisabled("%s", zoomLabel);
        ImGui::Separator();

        if (ImGui::MenuItem("Zoom In", "Ctrl+="))
            ZoomIn();
        if (ImGui::MenuItem("Zoom Out", "Ctrl+-"))
            ZoomOut();
        if (ImGui::MenuItem("Reset Zoom", "Ctrl+0"))
            ResetZoom();
        ImGui::EndMenu();
    }

#if defined(DEBUG)
    if (ImGui::BeginMenu("Debug"))
    {
        static const char* kTestFiles[] = {
            "commonmark-features.md",
            "images-local.md",
            "images-local-remote.md",
        };

        ImGui::TextDisabled("Load test file:");
        ImGui::Separator();

        std::string dir = GetTestDataDir();
        if (dir.empty())
        {
            ImGui::TextDisabled("(couldn't locate testdata/)");
        }
        else
        {
            for (const char* name : kTestFiles)
            {
                if (ImGui::MenuItem(name))
                    LoadFile(dir + "/" + name);
            }
        }
        ImGui::EndMenu();
    }
#endif

#if defined(_WIN32)
    if (ImGui::MenuItem("Options"))
        m_showOptionsDialog = true;
#endif

    if (ImGui::BeginMenu("Help"))
    {
        if (ImGui::MenuItem("Check for Updates"))
            OpenExternalUrl(kReleasesUrl);
        if (ImGui::MenuItem("About"))
            m_showAboutDialog = true;
        ImGui::EndMenu();
    }

    ImGui::Separator();
    if (ImGui::MenuItem("Exit"))
        m_quitRequested = true;
}

void MarkdownView::RenderDialogs()
{
    // Opened via a flag rather than calling OpenPopup() directly from the MenuItem above - MenuItem closes the popup stack it lives in on the same
    // frame it's clicked, and opening a brand-new popup into a stack that's mid-close doesn't reliably work. Deferring one frame sidesteps that.
    if (m_showAboutDialog)
    {
        ImGui::OpenPopup("About");
        m_showAboutDialog = false;
    }

    // Width fixed up front (rather than ImGuiWindowFlags_AlwaysAutoResize) so the markdown word-wrap - which wraps to
    // the window's own current content width - has a stable value to wrap against from the very first frame;
    // height still auto-fits the (fixed) content underneath that fixed width. NoResize since there's nothing
    // useful to resize into - it's a short, fixed document.
    // Extra WindowPadding (over ImGui's default) so the credits text isn't flush against the popup's edges - the
    // default padding reads fine for the main document view's own scrollable window, but this modal is small
    // enough that it shows.
    ImGui::SetNextWindowSize(ImVec2(440.0f, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f, 16.0f));
    if (ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_NoResize))
    {
        RichMd::RenderRaw(kAboutHeader);
        ImGui::Separator();
        ImGui::Spacing();
        RichMd::RenderRaw(kAboutLibraries);

        ImGui::Spacing();
        // Right-aligned rather than left, so it lines up under the credits text's own right edge instead of
        // floating at the window's left margin.
        float buttonWidth = ImGui::CalcTextSize("Close").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonWidth);
        if (ImGui::Button("Close"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();

#if defined(_WIN32)
    // Deferred one frame for the same reason as the About popup above.
    if (m_showOptionsDialog)
    {
        ImGui::OpenPopup("Options");
        m_showOptionsDialog = false;
    }

    if (ImGui::BeginPopupModal("Options", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        bool registered = IsFileAssociationRegistered();
        if (ImGui::Button(registered ? "Unregister .md handler" : "Register as .md handler"))
        {
            if (registered)
                UnregisterFileAssociation();
            else
                RegisterFileAssociation();
        }

        ImGui::SameLine();
        if (ImGui::Button("Close"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }

    // Deferred one frame for the same reason as the Options/About popups above - RegisterFileAssociation() runs
    // from inside the Options popup's own Button(), and OpenPopup() doesn't reliably stack a new popup onto one
    // that's mid-close on the same frame.
    if (m_showRegisterSuccessDialog)
    {
        ImGui::OpenPopup("Registered");
        m_showRegisterSuccessDialog = false;
    }

    if (ImGui::BeginPopupModal("Registered", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted("MiniMD is now registered for .md files.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Right-click a .md file and choose \"Open with\" to pick it (tick \"Always\" to make");
        ImGui::TextUnformatted("it the default), or set it under Settings > Apps > Default apps.");

        ImGui::Spacing();
        float buttonWidth = ImGui::CalcTextSize("Close").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonWidth);
        if (ImGui::Button("Close"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }

    if (m_showRegisterErrorDialog)
    {
        ImGui::OpenPopup("Registration failed");
        m_showRegisterErrorDialog = false;
    }

    if (ImGui::BeginPopupModal("Registration failed", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextUnformatted(m_registerErrorMessage.c_str());

        ImGui::Spacing();
        float buttonWidth = ImGui::CalcTextSize("Close").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - buttonWidth);
        if (ImGui::Button("Close"))
            ImGui::CloseCurrentPopup();

        ImGui::EndPopup();
    }
#endif
}

void MarkdownView::Render()
{
    // Reapplied every frame rather than just on a zoom action, since it's cheap and this keeps it a straight mirror of m_fontScale regardless of
    // what else might touch IO.
    ImGui::GetIO().FontGlobalScale = m_fontScale;
    UpdateZoomInput();

    // The document is a child window, which BeginPopupContextWindow() doesn't count as hovering this one.
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
        ImGui::OpenPopup("ContextMenu");
    RenderContextMenu();

    RichMd::BeginDocument("doc");
    // Inside BeginDocument() the current window is the document's own scroll area.
    if (m_scrollToTop)
    {
        ImGui::SetScrollY(0.0f);
        m_scrollToTop = false;
    }
    // Raw: Render() would unindent the file and resolve transclusions, neither of which CommonMark does.
    RichMd::RenderRaw(m_markdownText);
    RichMd::EndDocument();
}
