# Upscaler models the launcher carries

The launcher builds these files in (`launcher/CMakeLists.txt`) and writes
them into the upscaler's `models/` folder before a build, next to the ones
it downloads (docs/hd-textures.md). Players need no extra download.

| Files | Model | Author | Licence |
| --- | --- | --- | --- |
| `pbrify-span-4x.param`, `pbrify-span-4x.weights` | 4x-PBRify_UpscalerSPANV4 (SPAN), converted to ncnn | Kim2091 (part of PBRify_Remix) | CC0 1.0 |

Source: <https://openmodeldb.info/models/4x-PBRify-UpscalerSPANV4>. The
model is public domain (CC0); credit to Kim2091 all the same.

These are network weights, not game data: nothing from the game is in
them. The weights are kept as `.weights` because the repository's guards
refuse any `.bin` file (a game file type); the launcher writes them out as
`models/pbrify-span-4x.bin`, the name the upscaler reads.

## Making them again

`tools/scripts/convert_span_ncnn.py` converts the released `.pth` to the
ncnn files realesrgan-ncnn-vulkan (20220424) loads:

    python -m venv venv
    venv/Scripts/pip install torch spandrel pnnx    # spandrel 0.4.2, pnnx 20261020 were used
    venv/Scripts/python tools/scripts/convert_span_ncnn.py 4x-PBRify_UpscalerSPANV4.pth launcher/models pbrify-span-4x .weights

The ncnn inside that upscaler only registers the layers its own models use,
so the script rewrites SPAN's Sigmoid and Swish layers as BinaryOp chains.
The output for the same `.pth` and tool versions is the file here.
