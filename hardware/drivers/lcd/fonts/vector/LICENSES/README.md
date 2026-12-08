# Vector font sources and licenses

Every vf_*.c file names its source and license in its header comment. The
license texts are in this folder. `../blitmaps/make_fonts.sh` downloads the
sources and rebuilds the files here (and the blitmap fonts).

| Vector font | Source | License | File |
|---|---|---|---|
| vf_display | Orbitron (variable, weight axis set to 700) by Matt McInerney and the Orbitron Project Authors, from github.com/google/fonts `ofl/orbitron` | SIL OFL 1.1, Reserved Font Name "Orbitron" | orbitron-OFL.txt |

Naming rule from the license: the outlines are converted (SVG paths, one
weight of the variable font), which makes this a Modified Version under the
OFL, and it may not use the Reserved Font Name. It is called `vf_display`,
not "Orbitron". The license text has to ship with the font; keep this folder
next to the generated files.
