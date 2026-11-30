#pragma once

#include <string>
#include <vector>

#include "imgui.h"

namespace RichMd { struct Context; }

// Owns the loaded markdown text and renders it through imgui_rich_md. No menu bar - everything (reload, zoom, debug test files,
// .md registration, exit) lives in a right-click context menu over the document itself.
class MarkdownView
{
public:
    MarkdownView();
    ~MarkdownView();

    void LoadFile(const std::string& path);
    void LoadDefaultSample();

    void Render();

    // System fonts loaded once in main.cpp; one ImFont serves every size (Dear ImGui 1.92 dynamic fonts), so headings need no fonts of their own.
    struct FontSet
    {
        ImFont* regular = nullptr;
        ImFont* bold = nullptr;
        ImFont* italic = nullptr;
        ImFont* boldItalic = nullptr;
        ImFont* mono = nullptr;
    };

    // Handed in once at startup, after the fonts are built into the atlas in main.cpp.
    void SetFonts(const FontSet& fonts);

    // Window title text - "MiniMD - <loaded path>", or a fallback when nothing's loaded. main.cpp polls this once per frame and only calls
    // glfwSetWindowTitle() when it actually changes.
    std::string GetWindowTitle() const;

    // Set by the right-click menu's Exit item; main.cpp's loop checks this alongside glfwWindowShouldClose() so this class doesn't need to know
    // about GLFW/windowing at all.
    bool WantsQuit() const { return m_quitRequested; }

private:
    std::string m_markdownText;
    std::string m_currentPath;
    // Directory m_currentPath lives in - relative image paths resolve against this, see ResolveImagePath().
    std::string m_currentDir;
    std::string ResolveImagePath(const std::string& href) const;

    RichMd::Context* m_richCtx = nullptr;

    // Set whenever a new document is loaded so Render() can snap the window's scroll position back to the top on the next frame - otherwise a
    // shorter document loaded while scrolled down in a longer one just shows blank space (or the wrong section) until the user scrolls manually.
    bool m_scrollToTop = true;

    bool m_quitRequested = false;

    // Recent files, most-recently-opened first, persisted to a small text file in a per-user config dir (%APPDATA%\MiniMD or ~/.config/minimd - see
    // GetConfigDir() in the .cpp) so the list survives across runs. Only ever populated by successful LoadFile() calls.
    static constexpr size_t kMaxRecentFiles = 8;
    std::vector<std::string> m_recentFiles;
    void LoadRecentFiles();
    void SaveRecentFiles() const;
    void AddRecentFile(const std::string& path);

    // Mirrors io.FontGlobalScale - kept here rather than poking IO directly from the menu so zoom in/out/reset can clamp and share one code path.
    // Reapplied every frame at the top of Render(), so it affects the context menu and the document alike.
    float m_fontScale = 1.0f;
    void ZoomIn();
    void ZoomOut();
    void ResetZoom();
    void UpdateZoomInput();

    // Right-click popup over the document: Reload / Recent Files / View (zoom) / Debug (DEBUG builds only) /
    // Help (About, Check for Updates) / Options / Exit. Also owns the Options and About dialogs (each opened via
    // its own m_show*Dialog flag since a modal can't reliably be opened mid-popup on the same frame it's requested).
    void RenderContextMenu();
    void RenderMenuItems();
    void RenderDialogs();
    bool m_showOptionsDialog = false;
    bool m_showAboutDialog = false;

#if defined(_WIN32)
    // Registers MiniMD as an available "Open with" handler for .md files (HKCU, no admin rights needed). Windows 8+ won't let an app silently become
    // the *default* handler - that's gated behind user confirmation in Explorer/Settings - so this just makes MiniMD show up as a choice there.
    void RegisterFileAssociation();
    void UnregisterFileAssociation();
    bool IsFileAssociationRegistered() const;
    // Set by RegisterFileAssociation() on success/failure instead of native MessageBoxA calls, so the outcome
    // renders as an imgui popup (consistent with the rest of the UI) rather than a separate OS window on top of
    // the Options dialog. m_registerErrorMessage holds the failure text (empty when the success dialog is used).
    bool m_showRegisterSuccessDialog = false;
    bool m_showRegisterErrorDialog = false;
    std::string m_registerErrorMessage;
#endif
};
