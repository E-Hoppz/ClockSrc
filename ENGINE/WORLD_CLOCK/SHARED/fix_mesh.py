import os
import re

print("Applying surgical bind_vertices fix...")

# 1. Update include/frog_mesh.h
header_path = "include/frog_mesh.h"
if os.path.exists(header_path):
    with open(header_path, "r", encoding="utf-8") as f:
        content = f.read()
    
    if "bind_vertices" not in content:
        # Match FrogVertex *vertices; with flexible spacing and add bind_vertices
        new_content = re.sub(
            r'(FrogVertex\s*\*\s*vertices\s*;)',
            r'\1\n    FrogVertex *bind_vertices;',
            content,
            count=1
        )
        if new_content != content:
            with open(header_path, "w", encoding="utf-8") as f:
                f.write(new_content)
            print(f"[SUCCESS] Added bind_vertices pointer to {header_path}")
        else:
            print(f"[WARNING] Could not find 'FrogVertex *vertices;' in {header_path}")
    else:
        print(f"[SKIP] bind_vertices already exists in {header_path}")

# 2. Update src/frog_mesh.c
mesh_c_path = "src/frog_mesh.c"
if os.path.exists(mesh_c_path):
    with open(mesh_c_path, "r", encoding="utf-8") as f:
        content = f.read()

    updated = False

    # Initialize mesh->bind_vertices = NULL; in frog_mesh_load
    if "bind_vertices = NULL" not in content:
        content = re.sub(
            r'(mesh->vertices\s*=\s*\(FrogVertex\s*\*\)malloc\([^;]+;\s*)',
            r'\1    mesh->bind_vertices = NULL;\n',
            content,
            count=1
        )
        updated = True

    # Free mesh->bind_vertices in frog_mesh_unload
    if "free(mesh->bind_vertices)" not in content:
        content = re.sub(
            r'(if\s*\(\s*mesh->vertices\s*\)\s*free\(\s*mesh->vertices\s*\)\s*;)',
            r'\1\n        if(mesh->bind_vertices) free(mesh->bind_vertices);',
            content,
            count=1
        )
        updated = True

    if updated:
        with open(mesh_c_path, "w", encoding="utf-8") as f:
            f.write(content)
        print(f"[SUCCESS] Initialized and freed bind_vertices in {mesh_c_path}")
    else:
        print(f"[SKIP] {mesh_c_path} already handled.")

print("Done! Ready to build.")
