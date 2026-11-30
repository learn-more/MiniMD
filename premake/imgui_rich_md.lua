-- imgui_rich_md (https://github.com/pthom/imgui_rich_md) + MD4C. The upstream build is CMake-only, so its source list is mirrored here by hand.
-- No embedded assets and no URL download: the fonts come from main.cpp, and remote images are not fetched.

project "RichMd"
    kind "StaticLib"
    language "C++"
    cppdialect "C++17"
    staticruntime "on"

    targetdir ("../bin/" .. outputdir .. "/%{prj.name}")
    objdir ("../bin-int/" .. outputdir .. "/%{prj.name}")

    files
    {
        "../vendor/imgui_rich_md/imgui_rich_md/rich_md.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/rich_md.h",
        "../vendor/imgui_rich_md/imgui_rich_md/narrative_programming.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/narrative_programming.h",
        "../vendor/imgui_rich_md/imgui_rich_md/rich_md_host.h",
        "../vendor/imgui_rich_md/imgui_rich_md/internal/rich_md_renderer.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/internal/rich_md_renderer.h",
        "../vendor/imgui_rich_md/imgui_rich_md/internal/rich_md_internal.h",
        "../vendor/imgui_rich_md/imgui_rich_md/internal/rich_md_search.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/internal/rich_md_search.h",
        "../vendor/imgui_rich_md/imgui_rich_md/backends/mermaid/rich_md_mermaid.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/backends/mermaid/rich_md_mermaid.h",
        "../vendor/imgui_rich_md/imgui_rich_md/backends/mermaid/mermaid_model.h",
        "../vendor/imgui_rich_md/imgui_rich_md/backends/mermaid/mermaid_parse.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/backends/mermaid/mermaid_layout.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/backends/mermaid/mermaid_draw.cpp",
        "../vendor/imgui_rich_md/imgui_rich_md/third_party/stb_image_impl.cpp",
        "../vendor/md4c/src/md4c.c",
        "../vendor/md4c/src/md4c.h",
        "../vendor/md4c/src/entity.c",
        "../vendor/md4c/src/entity.h",
    }

    includedirs
    {
        "../vendor/imgui",
        "../vendor/imgui_rich_md",
        "../vendor/md4c/src",
    }

    defines { "IMGUI_RICHMD_WITH_MERMAID" }

    filter "system:windows"
        systemversion "latest"
        defines { "_CRT_SECURE_NO_WARNINGS" }

    filter "system:linux"
        pic "on"

    filter {}
