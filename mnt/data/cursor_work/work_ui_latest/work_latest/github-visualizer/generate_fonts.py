
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

source = "assets/fonts/Quicksand-VariableFont_wght.ttf"

weights = [400, 500, 600, 700]

for weight in weights:
    font = TTFont(source)

    static_font = instantiateVariableFont(
        font,
        {"wght": weight},
        inplace=False
    )

    output = f"assets/fonts/Quicksand-{weight}.ttf"
    static_font.save(output)

    print(f"Generated: {output}")
