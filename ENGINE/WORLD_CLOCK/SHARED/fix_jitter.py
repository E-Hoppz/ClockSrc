import os

print("Fixing prototype placement in include/frog_physics.h...")

h_path = "include/frog_physics.h"
if os.path.exists(h_path):
    with open(h_path, "r", encoding="utf-8") as f:
        content = f.read()

    # 1. Remove the misplaced line at the top
    content = content.replace("float frog_physics_get_resonance_jitter(struct WorldClock *wc);\n\n", "")
    content = content.replace("float frog_physics_get_resonance_jitter(struct WorldClock *wc);\n", "")

    # 2. Place it right next to frog_physics_get_wave_height (where struct WorldClock is valid)
    target = "float frog_physics_get_wave_height(float x, float z, struct WorldClock *wc);"
    if target in content and "frog_physics_get_resonance_jitter" not in content:
        replacement = target + "\nfloat frog_physics_get_resonance_jitter(struct WorldClock *wc);"
        content = content.replace(target, replacement, 1)

    with open(h_path, "w", encoding="utf-8") as f:
        f.write(content)
    print("[SUCCESS] Properly placed prototype in include/frog_physics.h")

# Verify implementation in src/frog_physics.c
c_path = "src/frog_physics.c"
if os.path.exists(c_path):
    with open(c_path, "r", encoding="utf-8") as f:
        c_content = f.read()

    if "frog_physics_get_resonance_jitter" not in c_content:
        c_content += """
float frog_physics_get_resonance_jitter(WorldClock *wc) {
    if (!wc) return 0.0f;
    return (float)(wc->audio.sample_count % 100) / 100.0f;
}
"""
        with open(c_path, "w", encoding="utf-8") as f:
            f.write(c_content)
        print("[SUCCESS] Appended implementation to src/frog_physics.c")

print("Done! Ready to build.")
