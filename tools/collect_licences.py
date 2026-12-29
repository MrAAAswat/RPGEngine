"""Writes licences/: the licence texts of everything linked into RPGEnginePlayer,
taken word for word from the sources a build uses. An exported game carries them.

    python tools/collect_licences.py JSON_SOURCE [WINPTHREADS_COPYING]

JSON_SOURCE: nlohmann/json's sources (build/_deps/json-src). WINPTHREADS_COPYING: the
COPYING of mingw-w64's winpthreads (MSYS2 and Git for Windows have it in
mingw64/share/licenses/libwinpthread); without it the file that is there stays.

Run it again when a library in PTSD/cmake/Dependencies.cmake or its options change:
what is linked shows in `ninja -t deps`. A text that moved stops the script.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIB = ROOT / "PTSD" / "lib"
FREETYPE = "sdl2_ttf/external/freetype/"


def read(path):
    return path.read_text(encoding="utf-8").replace("\r\n", "\n")


def part(path, start, end):
    """The lines from the one holding `start` to the next one holding `end`."""
    lines = read(path).split("\n")
    first = next((i for i, line in enumerate(lines) if start in line), None)
    last = None if first is None else next((i for i in range(first, len(lines)) if end in lines[i]), None)
    if last is None:
        sys.exit(f"{path}: no text from {start!r} to {end!r}")
    return "\n".join(lines[first:last + 1])


STB = ("This software is available under 2 licenses", "WITH THE SOFTWARE OR THE USE")
DEALINGS = "OTHER DEALINGS IN THE SOFTWARE"


def files(json):
    # name -> what it holds: (title, whole file) or (title, file, text on the first line, text on the last)
    return {
        "RPGEngine.txt": [("RPGEngine", ROOT / "LICENSE")],
        "PTSD.txt": [("PTSD, Practical Tools for Simple Design", ROOT / "PTSD" / "LICENSE")],
        "SDL2.txt": [
            ("SDL", "sdl2/LICENSE.txt"),
            ("HIDAPI, in SDL (used under the BSD-style licence)", "sdl2/src/hidapi/LICENSE-bsd.txt"),
            ("yuv2rgb, in SDL", "sdl2/src/video/yuv2rgb/LICENSE"),
            ("fdlibm, in SDL", "sdl2/src/libm/math_private.h", "Copyright (C) 1993", "is preserved."),
            ("SDL_gfx's rotozoom, in SDL", "sdl2/src/render/software/SDL_rotate.c", "Copyright (C) 2001-2011", "aschiffler at"),
            ("Steam controller support, in SDL", "sdl2/src/joystick/controller_type.h", "Copyright (C) Valve",
             "3. This notice may not be removed"),
            ("qsort, in SDL", "sdl2/src/stdlib/SDL_qsort.c", "Copyright (c) 1998-2016 Gareth", "*/"),
            ("imKStoUCS, in SDL (Linux)", "sdl2/src/events/imKStoUCS.c", "Copyright (C) 2003-2006", "DEALINGS IN THE SOFTWARE"),
        ],
        "SDL2_image.txt": [
            ("SDL_image", "sdl2_image/LICENSE.txt"),
            ("stb_image, in SDL_image", "sdl2_image/stb_image.h", *STB),
            ("miniz, in SDL_image", "sdl2_image/miniz.h", "This is free and unencumbered", "unlicense.org/>"),
            ("Tiny JPEG, in SDL_image", "sdl2_image/tiny_jpeg.h", "This software is in the public domain", "modify this file"),
            ("NanoSVG, in SDL_image", "sdl2_image/nanosvg.h", "Copyright (c) 2013-14", "Maxim Shemanarev"),
            ("QOI, in SDL_image", "sdl2_image/qoi.h", "The MIT License(MIT)", "SOFTWARE."),
            ("The GIF reader, in SDL_image", "sdl2_image/IMG_gif.c", "Copyright 1990", "express or implied warranty"),
        ],
        "SDL2_mixer.txt": [
            ("SDL_mixer", "sdl2_mixer/LICENSE.txt"),
            ("dr_mp3 (dr_libs), in SDL_mixer", "sdl2_mixer/src/codecs/dr_libs/LICENSE"),
            ("stb_vorbis, in SDL_mixer", "sdl2_mixer/src/codecs/stb_vorbis/stb_vorbis.h", *STB),
        ],
        "SDL2_ttf.txt": [("SDL_ttf", "sdl2_ttf/LICENSE.txt")],
        "FreeType.txt": [
            ("FreeType (used under the FreeType License, below)", FREETYPE + "LICENSE.TXT"),
            ("The FreeType License", FREETYPE + "docs/FTL.TXT"),
            ("Adobe's code, in FreeType", FREETYPE + "src/psaux/psarrst.c", "Copyright 2007-2013 Adobe", "and you accept them fully"),
            ("The BDF driver, in FreeType", FREETYPE + "src/bdf/README", "Copyright", "USE OR OTHER DEALINGS IN THE SOFTWARE"),
            ("Portions of the BDF driver, in FreeType", FREETYPE + "src/bdf/bdflib.c", "Copyright 2000", DEALINGS),
            ("The hash functions, in FreeType", FREETYPE + "include/freetype/internal/fthash.h", "Copyright 2000", DEALINGS),
            ("The PCF driver, in FreeType", FREETYPE + "src/pcf/README", "Copyright", "USE OR OTHER DEALINGS IN THE SOFTWARE"),
            ("The PCF driver's utilities, in FreeType", FREETYPE + "src/pcf/pcfutil.c", "Copyright 1990", "written authorization"),
            ("zlib, in FreeType", FREETYPE + "src/gzip/zlib.h", "Copyright (C) 1995-2022", "madler@"),
        ],
        "GLEW.txt": [("GLEW", "glew/LICENSE.txt")],
        "glm.txt": [("OpenGL Mathematics (GLM)", "glm/copying.txt")],
        "Dear ImGui.txt": [
            ("Dear ImGui", "imgui/LICENSE.txt"),
            ("stb_truetype, stb_rect_pack and stb_textedit, in Dear ImGui", "imgui/imstb_truetype.h", *STB),
            ("gl3w, in Dear ImGui", "imgui/backends/imgui_impl_opengl3_loader.h", "This is free and unencumbered", DEALINGS[6:]),
            ("The font ProggyClean, in Dear ImGui", "imgui/imgui_draw.cpp", "// ProggyClean.ttf", "// Download"),
        ],
        "spdlog.txt": [
            ("spdlog", "spdlog/LICENSE"),
            ("{fmt}, in spdlog", "spdlog/include/spdlog/fmt/bundled/fmt.license.rst"),
        ],
        "JSON for Modern C++.txt": [
            ("JSON for Modern C++", json / "LICENSE.MIT"),
            ("Its number writer, Grisu2", json / "include/nlohmann/detail/conversions/to_chars.hpp",
             "The code is distributed under the MIT", "Florian Loitsch"),
            ("Its UTF-8 decoder", json / "include/nlohmann/detail/output/serializer.hpp", "@copyright", "@copyright"),
        ],
    }


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    out = ROOT / "licences"
    out.mkdir(exist_ok=True)
    made = files(pathlib.Path(sys.argv[1]).resolve())
    if len(sys.argv) == 3:
        made["winpthreads (Windows).txt"] = [("winpthreads, of mingw-w64", pathlib.Path(sys.argv[2]).resolve())]
    for name, parts in made.items():
        text = ""
        for title, source, *lines in parts:
            path = LIB / source   # an absolute path stays as it is
            text += f"{title}\n{'=' * len(title)}\n\n{(part(path, *lines) if lines else read(path)).strip(chr(10))}\n\n\n"
        (out / name).write_text(text.rstrip("\n") + "\n", encoding="utf-8", newline="\n")


main()
