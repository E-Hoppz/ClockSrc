import os
import re

print("Healing Makefile and frog_main.c...")

# 1. Fix pvr_list_end -> pvr_list_finish across all C files
for root, _, files in os.walk("src"):
    for file in files:
        if file.endswith((".c", ".h")):
            path = os.path.join(root, file)
            with open(path, "r", encoding="utf-8", errors="ignore") as f:
                content = f.read()
            if "pvr_list_end" in content:
                content = content.replace("pvr_list_end", "pvr_list_finish")
                with open(path, "w", encoding="utf-8") as f:
                    f.write(content)
                print(f"[FIX] Replaced pvr_list_end with pvr_list_finish in {path}")

# 2. Add frog_entity.o and frog_asset.o to Makefile
if os.path.exists("Makefile"):
    with open("Makefile", "r", encoding="utf-8") as f:
        makefile = f.read()

    needed = []
    if "frog_entity.o" not in makefile:
        needed.append("src/frog_entity.o")
    if "frog_asset.o" not in makefile:
        needed.append("src/frog_asset.o")

    if needed:
        # Append to OBJS before the rules
        lines = makefile.splitlines()
        inserted = False
        new_lines = []
        for line in lines:
            new_lines.append(line)
            if line.startswith("OBJS") and not inserted:
                new_lines.append(f"OBJS += {' '.join(needed)}")
                inserted = True
        
        if not inserted:
            new_lines.append(f"\nOBJS += {' '.join(needed)}\n")

        with open("Makefile", "w", encoding="utf-8") as f:
            f.write("\n".join(new_lines) + "\n")
        print(f"[FIX] Added {', '.join(needed)} to Makefile OBJS list.")
    else:
        print("[OK] Makefile already contains frog_entity.o and frog_asset.o")

print("Done! Ready to build.")
