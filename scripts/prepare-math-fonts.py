"""Prepare the Qt math family from the original preview's KaTeX WOFF2 files.

Run with fontTools and Brotli, passing the path to assets/katex/fonts from
the WebEngine revision. The generated faces are included in normal builds.
"""
import argparse
from copy import deepcopy
from pathlib import Path
from shutil import copyfile

from fontTools import subset
from fontTools.ttLib import TTFont


def include_upright_symbols(font, upright):
    # JKQTMathText checks coverage in the italic face before selecting the
    # upright face to draw operators such as infinity.
    cmap = font.getBestCmap()
    for codepoint, name in upright.getBestCmap().items():
        if codepoint in cmap:
            continue
        target = f"upright.{name}"
        if target not in font["glyf"]:
            glyph = deepcopy(upright["glyf"][name])
            assert not glyph.isComposite()  # These KaTeX faces contain simple outlines.
            glyph.removeHinting()
            font["glyf"][target] = glyph
            font["hmtx"][target] = upright["hmtx"][name]
        for table in font["cmap"].tables:
            if table.isUnicode():
                table.cmap[codepoint] = target


def make_face(source, destination, family, style, upright=None, codepoints=None):
    with TTFont(source, recalcTimestamp=False) as font:
        if codepoints:
            keep = subset.Subsetter()
            keep.populate(unicodes=codepoints)
            keep.subset(font)
        if upright:
            with TTFont(upright) as roman:
                include_upright_symbols(font, roman)
        names = font["name"]
        full = f"{family} {style}"
        postscript = full.replace(" ", "")
        for record in names.names:
            value = {1: family, 2: style, 3: postscript, 4: full, 6: postscript,
                     16: family, 17: style}.get(record.nameID)
            if value:
                record.string = value.encode(record.getEncoding())
        # The web version selects faces via CSS. Qt selects their native style bits.
        bold = "Bold" in style
        italic = "Italic" in style
        font["head"].macStyle = int(bold) | (int(italic) << 1)
        font["OS/2"].fsSelection = (int(italic) | (int(bold) << 5)
                                     | (int(not bold and not italic) << 6))
        font["OS/2"].usWeightClass = 700 if bold else 400
        font.flavor = None  # Use TrueType outlines directly on native font backends.
        font.save(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    source = parser.parse_args().source
    dest = Path(__file__).resolve().parents[1] / "assets/math"
    for original, style in [("Main-Regular", "Regular"), ("Math-Italic", "Italic"),
                            ("Main-Bold", "Bold"), ("Math-BoldItalic", "Bold Italic")]:
        make_face(source / f"KaTeX_{original}.woff2", dest / f"{style.replace(' ', '')}.ttf",
                  "Fastmark Math", style,
                  source / f"KaTeX_Main-{'Bold' if 'Bold' in style else 'Regular'}.woff2"
                  if "Italic" in style else None)
    make_face(source / "KaTeX_Size2-Regular.woff2", dest / "Display.ttf", "Fastmark Display", "Regular")
    for style in ["Regular", "Bold"]:
        make_face(source / f"KaTeX_Caligraphic-{style}.woff2", dest / f"Calligraphic{style}.ttf",
                  "Fastmark Calligraphic", style)
        make_face(source / f"KaTeX_Fraktur-{style}.woff2", dest / f"Fraktur{style}.ttf",
                  "Fastmark Fraktur", style)
    make_face(source / "KaTeX_Script-Regular.woff2", dest / "Script.ttf", "Fastmark Script", "Regular")
    # Keep the AMS forms of the empty set, complement and negated existential quantifier.
    make_face(source / "KaTeX_AMS-Regular.woff2", dest / "Variants.ttf",
              "Fastmark Variants", "Regular", codepoints=[0x2201, 0x2204, 0x2205])
    copyfile(source / "OFL.txt", dest / "OFL.txt")
