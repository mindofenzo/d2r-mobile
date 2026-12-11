#!/usr/bin/env python3
"""
Generates zero-RomFS shell stand-in headers/sources into DM_GEN_DIR for building
D2RMobile-android.apk (shell APK) on GitHub Actions or any machine without Switch game files.

At runtime on the phone, the APK loads all real tables from the user's already-imported
files/dm/derived.tsv via dm/host/dm_derived_rt.h — identical to upstream's release shell APK.
"""
import hashlib
import json
import sys
from pathlib import Path

def sha256_bytes(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()

def main() -> None:
    if len(sys.argv) != 2:
        sys.exit("Usage: gen_shell_stubs_no_romfs.py <output_gen_dir>")

    out = Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)

    repo_root = Path(__file__).resolve().parents[3]
    ios_dir = repo_root / "dm" / "ios"
    mpath = ios_dir / "Sources" / "TouchArt" / "native_art_manifest.json"
    gpath = ios_dir / "docs" / "native_art_v1_geometry.json"
    bpath = ios_dir / "docs" / "touch_layout_spec_native_binding_v5.json"
    impl_path = ios_dir / "tools" / "native_art" / "implementation.c.inc"

    man = json.loads(mpath.read_text(encoding="utf-8"))
    assets = {a["asset"]: a for a in man["assets"]}
    atlases = [assets[f"dm_native_skill_{i}.png"] for i in range(len(man["class_order"]))]
    n_trows = int(man.get("descriptor_rows", 429))

    # 1. dm_hud_exp.h (loaded at runtime from derived.tsv EXP rows)
    (out / "dm_hud_exp.h").write_text(
        """// Shell stand-in (zero-RomFS): loaded at runtime from files/dm/derived.tsv (EXP)
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include "dm_derived_rt.h"
static uint32_t k_exp[100];
static void k_exp_row(char **f, int n, void *ctx) {
    int *i = ctx;
    for (int k = 0; k < n && *i < 100; k++)
        k_exp[(*i)++] = (uint32_t)strtoul(f[k], NULL, 10);
}
static int k_exp_load(void) {
    int i = 0;
    dm_derived_each("EXP", k_exp_row, &i);
    return i == 100 ? 0 : -1;
}
__attribute__((constructor)) static void k_exp_reg(void) { dm_derived_register(k_exp_load); }
""",
        encoding="utf-8",
    )

    # 2. dm_vault_tab.h (runtime-sized buffers loaded from derived.tsv VTPART/VTROW/VTSET)
    (out / "dm_vault_tab.h").write_text(
        """// Shell stand-in (zero-RomFS): loaded at runtime from files/dm/derived.tsv
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dm_derived_rt.h"
#define VT_MAX_PART 32
#define VT_MAX_ROW  2048
#define VT_MAX_SET  128
static int vt_npart_rt = 1;
static int vt_nrow_rt  = 0;
static int vt_nset_rt  = 0;
#define VT_NPART vt_npart_rt
#define VT_NROW  vt_nrow_rt
#define VT_NSET  vt_nset_rt
static const char *vt_part_name[VT_MAX_PART];
typedef struct { uint8_t kind, part, tier; uint16_t row, lvl; int16_t set; const char *key, *icon; } vt_row;
static vt_row vt_rows[VT_MAX_ROW];
static const char *vt_set_key[VT_MAX_SET];
static void vt_part_cb(char **f, int n, void *ctx) {
    int *i = ctx;
    if (n >= 1 && *i < VT_MAX_PART) vt_part_name[(*i)++] = strdup(f[0]);
}
static void vt_set_cb(char **f, int n, void *ctx) {
    int *i = ctx;
    if (n >= 1 && *i < VT_MAX_SET) vt_set_key[(*i)++] = strdup(f[0]);
}
static void vt_row_cb(char **f, int n, void *ctx) {
    int *i = ctx;
    if (n < 8 || *i >= VT_MAX_ROW) return;
    vt_rows[(*i)++] = (vt_row){
        (uint8_t)atoi(f[0]), (uint8_t)atoi(f[1]), (uint8_t)atoi(f[2]),
        (uint16_t)atoi(f[3]), (uint16_t)atoi(f[4]), (int16_t)atoi(f[5]),
        strdup(f[6]), strdup(f[7])
    };
}
static int vt_load(void) {
    int a = 0, b = 0, c = 0;
    dm_derived_each("VTPART", vt_part_cb, &a);
    dm_derived_each("VTROW", vt_row_cb, &b);
    dm_derived_each("VTSET", vt_set_cb, &c);
    for (int i = a; i < VT_MAX_PART; i++) vt_part_name[i] = "";
    for (int i = c; i < VT_MAX_SET; i++) vt_set_key[i] = "";
    for (int i = b; i < VT_MAX_ROW; i++) vt_rows[i] = (vt_row){ .set = -1, .key = "", .icon = "" };
    vt_npart_rt = a > 0 ? a : 1;
    vt_nrow_rt  = b;
    vt_nset_rt  = c;
    return (a > 0 && b > 0) ? 0 : -1;
}
__attribute__((constructor)) static void vt_reg(void) { dm_derived_register(vt_load); }
""",
        encoding="utf-8",
    )

    # 3. dm_bright_levels.inc (safe fallback entry; dm_bright.c uses ambient formula)
    (out / "dm_bright_levels.inc").write_text("{ 0, 0, 0, 0 },\n", encoding="utf-8")

    # 4. dm_touch_native_art.c (loaded at runtime from derived.tsv TAROW rows)
    lines = [
        "/* Shell stand-in (zero-RomFS): skill icon table loaded from derived.tsv (TAROW) */",
        '#include "dm_touch_native_art.h"',
        '#include "dm_input.h"',
        "#include <stddef.h>",
        "#include <stdio.h>",
        "#include <stdlib.h>",
        '#include "dm_derived_rt.h"',
        "const dm_ta_atlas dm_ta_atlases[DM_TA_ATLASES]={",
    ]
    for a in atlases:
        lines.append(
            ' {"%s",%d,%d,%d,%d,%d},'
            % (a["asset"][:-4], a["atlas_px"][0], a["atlas_px"][1], a["frame_width"], a["frame_pitch"], a["frame_count"])
        )
    lines += [
        "};",
        f'const char dm_ta_manifest_sha[]="{sha256_bytes(mpath.read_bytes())}";',
        f'const char dm_ta_geometry_sha[]="{sha256_bytes(gpath.read_bytes())}";',
        f'const char dm_ta_binding_sha[]="{sha256_bytes(bpath.read_bytes())}";',
        f"static struct {{ uint32_t id; int atlas,frame; }} rows[{n_trows}];",
        "static void ta_row_cb(char **f, int n, void *ctx) {",
        "    int *i = ctx;",
        "    if (n < 3 || *i >= (int)(sizeof rows / sizeof rows[0])) return;",
        "    rows[*i].id = (uint32_t)strtoul(f[0], NULL, 10);",
        "    rows[*i].atlas = atoi(f[1]);",
        "    rows[*i].frame = atoi(f[2]);",
        "    (*i)++;",
        "}",
        "static int ta_load(void) {",
        "    int i = 0;",
        '    dm_derived_each("TAROW", ta_row_cb, &i);',
        "    for (int k = i; k < (int)(sizeof rows / sizeof rows[0]); k++) {",
        "        rows[k].id = UINT32_MAX - 1; rows[k].atlas = rows[k].frame = -1;",
        "    }",
        "    return i > 0 ? 0 : -1;",
        "}",
        "__attribute__((constructor)) static void ta_reg(void) { dm_derived_register(ta_load); }",
        impl_path.read_text(encoding="utf-8"),
    ]
    (out / "dm_touch_native_art.c").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Generated zero-RomFS shell stubs in {out} (TAROW capacity={n_trows})")

if __name__ == "__main__":
    main()
