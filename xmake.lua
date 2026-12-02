add_rules("mode.debug", "mode.release")
set_policy("package.requires_lock", true)

add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")

option("target_type")
    set_default("client")
    set_showmenu(true)
    set_values("server", "client")
option_end()

package("preloader")
    set_homepage("https://github.com/LiteLDev/preloader-android")
    set_description("Preloader Android")
    add_urls("https://github.com/LiteLDev/preloader-android.git")
    add_versions("main", "main")
    add_deps("cmake")
    on_install("android", function (package)
        import("package.tools.cmake").install(package)
    end)
package_end()

if is_plat("android") then
    add_requires("preloader")
end
add_requires("nlohmann_json v3.11.3")
add_requires("glm")
add_requires("entt")
add_requires("fmt")
if is_plat("windows") then
    add_requires("levilamina", {configs = {target_type = get_config("target_type")}})
    add_requires("levibuildscript")
end

target("BedrockToolsSDK")
    set_kind("headeronly")
    add_headerfiles("include/(bedrocktools/**.hpp)")
    add_includedirs("include", {public = true})
    add_packages("entt", {public = true})
    add_defines("ENTT_PACKED_PAGE=128", "ENTT_SPARSE_PAGE=2048", {public = true})

target("BedrockTools")
    set_kind("shared")
    set_languages("c++20")
    add_deps("BedrockToolsSDK", {public = true})
    add_includedirs("src", "third_party")
    add_packages("nlohmann_json", "glm", "fmt")

    if is_plat("android") then
        set_strip("all")
        add_files("src/main.cpp", "src/core/**.cpp", "src/sdk/**.cpp", "src/config/*.cpp", "src/launcher/*.cpp", "src/modules/**.cpp")
        add_packages("preloader")
        set_runtimes("c++_shared")
        add_cxflags("-fPIC", "-O2", "-ffunction-sections", "-fdata-sections", "-fexceptions", "-w")
        add_cxxflags("-fno-rtti")
        add_shflags("-Wl,--gc-sections", "-Wl,--hash-style=gnu", "-Wl,-z,max-page-size=16384",
                    "-Wl,-soname,libBedrockTools.so")
        add_links("android", "log", "EGL", "GLESv3", "GLESv2")

        after_build(function (target)
            import("lib.detect.find_tool")
            local python = find_tool("python3") or find_tool("python")
            local args = {}
            if not python then
                python = find_tool("py")
                if python then table.insert(args, "-3") end
            end
            assert(python, "Python 3 is required to package BedrockTools.levipack")
            table.insert(args, path.join(os.projectdir(), "scripts", "package_levipack.py"))
            table.insert(args, "--library")
            table.insert(args, target:targetfile())
            table.insert(args, "--icon")
            table.insert(args, path.join(os.projectdir(), "assets", "bedrocktools.png"))
            table.insert(args, "--font")
            table.insert(args, path.join(os.projectdir(), "resources", "minecraft.ttf"))
            table.insert(args, "--version-header")
            table.insert(args, path.join(os.projectdir(), "include", "bedrocktools", "Version.hpp"))
            table.insert(args, "--output")
            table.insert(args, path.join(target:targetdir(), "BedrockTools.levipack"))
            os.vrunv(python.program, args)
        end)
    end

    if is_plat("windows") then
        add_rules("@levibuildscript/linkrule")
        add_rules("@levibuildscript/modpacker")
        add_defines("NOMINMAX", "UNICODE", "_HAS_CXX23=1")
        set_exceptions("none") -- To avoid conflicts with /EHa.
        add_cxflags("/EHa", "/utf-8", "/W4", "/w44265", "/w44289", "/w44296", "/w45263", "/w44738", "/w45204")
        add_cxflags(
            "/EHs",
            "-Wno-microsoft-cast",
            "-Wno-invalid-offsetof",
            "-Wno-c++2b-extensions",
            "-Wno-microsoft-include",
            "-Wno-overloaded-virtual",
            "-Wno-ignored-qualifiers",
            "-Wno-missing-field-initializers",
            "-Wno-potentially-evaluated-expression",
            "-Wno-pragma-system-header-outside-header",
            {tools = {"clang_cl"}}
        )
        set_toolchains("clang-cl")
        add_packages("levilamina")

        -- Platform-neutral sources (modules, config, registry) plus the PC
        -- platform layer; Android-only files are excluded.
        add_files("src/main.cpp", "src/config/*.cpp", "src/modules/**.cpp")
        add_files("src/launcher/ModuleMenu.cpp")
        add_files("src/mod/MemoryOperators.cpp")
        add_files("src/platform/pc/**.cpp")
        remove_files(
            "src/modules/visual/motionblur.cpp",
            "src/modules/visual/fpsunlocker.cpp",
            "src/modules/visual/fullbright.cpp",
            "src/modules/visual/coloredlights/ColoredLightsFeature.cpp"
        )
        add_includedirs("src/platform/pc/shim", {interface = false})
        add_syslinks("user32", "gdi32", "d3d11", "dxgi", "d3dcompiler", "winhttp", "ole32")
    end
