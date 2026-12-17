import re
import os

file_path = r"C:\Users\fyoup\Desktop\KDFramework2.0\KDFW2\Application\Src\1_Framework\Component\KdOsmComponent.cpp"

with open(file_path, 'r', encoding='utf-8') as f:
    content = f.read()

lines = content.split('\n')

top_part = []
methods = {}

in_method = False
current_method_sig = []
current_method_body = []
current_method_name = ""
brace_count = 0

i = 0
while i < len(lines):
    line = lines[i]
    
    if not in_method:
        # Check if we are starting a KdOsmComponent method
        if ('KdOsmComponent::' in line or '::KdOsmComponent' in line) and not line.strip().startswith('//'):
            m = re.search(r'KdOsmComponent::(\w+)', line)
            if m:
                # Is it a definition?
                is_def = False
                temp_i = i
                temp_line = line
                while temp_i < len(lines):
                    if ';' in temp_line and '{' not in temp_line:
                        break
                    if '{' in temp_line:
                        is_def = True
                        break
                    temp_i += 1
                    if temp_i < len(lines):
                        temp_line += lines[temp_i]
                
                if is_def:
                    in_method = True
                    current_method_name = m.group(1)
                    
                    # Backtrack top_part to move comments above the method to current_method_sig
                    comments = []
                    # Also grab any whitespace
                    while top_part and (top_part[-1].strip().startswith('//') or top_part[-1].strip() == ''):
                        comments.insert(0, top_part.pop())
                    
                    # keep separating blank lines in top_part if there are too many, but let's just take them all
                    # actually let's only take up to one //================= block and its blank lines
                    
                    current_method_sig = comments
                    current_method_sig.append(line)
                    
                    brace_count = line.count('{') - line.count('}')
                    if brace_count == 0 and '{' in line:
                        # single line method
                        methods.setdefault(current_method_name, []).append('\n'.join(current_method_sig))
                        in_method = False
                        current_method_name = ""
                        current_method_sig = []
                        current_method_body = []
                    
                    i += 1
                    continue

        top_part.append(line)
    else:
        current_method_body.append(line)
        brace_count += line.count('{') - line.count('}')
        if brace_count == 0:
            in_method = False
            full_method = '\n'.join(current_method_sig + current_method_body)
            methods.setdefault(current_method_name, []).append(full_method)
            current_method_name = ""
            current_method_sig = []
            current_method_body = []
            
    i += 1

# If there is trailing stuff (e.g. empty lines or closing things not captured), it's in top_part? No, anything after last method is in top_part.
# Wait, if `in_method` is False, we just append to `top_part`. So `top_part` actually contains everything that is NOT a method!
# But we want to preserve the top part, and then insert methods, and then the bottom part.
# The way our logic works, `top_part` has the headers and static functions, and then interspersed non-method lines (like empty lines).
# Wait, if we just stitch `top_part` + methods, we might put methods at the very end of the file. That's actually correct!
# But wait, any global stuff between methods got pushed to `top_part`. Is there any?
# We can check what's in top_part.
# Actually, the file structure is: Includes -> Static Vars -> Static funcs -> Methods.
# So all methods are at the bottom. `top_part` is basically everything before the first method, plus some empty lines between methods.
# We should probably strip trailing empty lines from `top_part` before appending methods.

while top_part and top_part[-1].strip() == '':
    top_part.pop()

desired_order = [
    # ライフサイクル
    ("Awake", "//=========================================================\n// ライフサイクル / Update / Load 等\n//========================================================="),
    ("Start", None), ("Update", None), ("HeavyUpdate", None),
    
    # シリアライズ
    ("Deserialize", "\n//=========================================================\n// シリアライズ\n//========================================================="),
    ("PostDeserialize", None), ("Serialize", None),
    
    # 座標・タイル更新
    ("UpdatePlayerLatLon", "\n//=========================================================\n// 座標・LOD\n//========================================================="),
    ("SetPlayerWorldPos", None), ("UpdateLod", None), ("UpdateDestructibles", None),
    
    # データロード・操作
    ("Load", "\n//=========================================================\n// データロード・キャッシュ\n//========================================================="),
    ("LoadFromPBF", None), ("SaveTileToDisk", None), ("LoadTileFromDisk", None), ("CheckOnline", None), ("ClearOldTiles", None),
    ("GetOrLoadTile", None), ("ShrinkTileCache", None), ("ProcessAsyncBuilds", None), ("GetOSMTile", None), 
    ("SerializeMesh", "\n//=========================================================\n// Mesh シリアライズ\n//========================================================="),
    ("DeserializeMesh", None),
    
    # 生成
    ("GenerateBuildingsFromTile", "\n//=========================================================\n// 建物生成\n//========================================================="),
    ("SpawnDestructibleBuilding", None), ("SampleTerrainHeight", None), 
    ("BuildTileCacheFromPbf", "\n//=========================================================\n// タイルキャッシュ生成\n//========================================================="),
    ("GenerateVoxelColliders", None), ("CreateBuildingFromLodSet", None), ("CreateModelObjectFromMesh", None),

    # ImGui
    ("Editor_ImGui", "\n//=========================================================\n// ImGui\n//========================================================="),

    # 内部生成
    ("GenerateObjectsFromOSM", "\n//=========================================================\n// 巨大メッシュ生成\n//========================================================="),
    ("GenerateObjectsFromOSM_InRange", None), ("GenerateTerrain", None), ("AppendMesh", None),
    ("LoadOSM", "\n//=========================================================\n// OSM / PBF / DEM\n//========================================================="),
    ("LoadPBF_All", None), ("LoadPbfTile", None), ("LoadTileFromPbf", None), ("LoadHeightmap", None),
    
    # メッシュ・モデル
    ("CreateBuildingMesh", "\n//=========================================================\n// 建物メッシュ構築\n//========================================================="),
    ("CreateBuildingModel", None), ("CreateTerrainMesh", None), ("MakeBoxMesh", None),
    ("BuildBuildingMeshData", None), ("BuildBuildingMeshData_LOD1_FromLOD0", None), ("BuildBuildingMeshData_LOD2_FromLOD0", None),
    ("BuildBuildingMeshData_AllLOD", None), ("CreateLodObject", None),
    
    # 空間管理
    ("BuildSpatialGrid", "\n//=========================================================\n// 空間グリッド\n//=========================================================")
]

out_lines = top_part.copy()
out_lines.append("")

used_keys = set()

for method_tuple in desired_order:
    if isinstance(method_tuple, tuple):
        name = method_tuple[0]
        header = method_tuple[1]
    else:
        name = method_tuple
        header = None
        
    if name in methods:
        if header:
            out_lines.append(header)
        for overload in methods[name]:
            # Clean up leading/trailing empty lines inside the method's captured comment block
            overload_lines = overload.split('\n')
            
            # Since we manually inject headers, we can optionally strip old headers (//=========)
            # from the captured method block.
            # Let's strip any starting lines that are pure comments or empty lines to avoid double headers
            idx = 0
            while idx < len(overload_lines):
                if overload_lines[idx].strip() == '' or overload_lines[idx].strip().startswith('//'):
                    idx += 1
                else:
                    break
            
            cleaned_overload = '\n'.join(overload_lines[idx:])
            out_lines.append(cleaned_overload)
            out_lines.append("")
        used_keys.add(name)

# Append any methods that weren't in desired_order
for name, overloads in methods.items():
    if name not in used_keys:
        out_lines.append("\n//=========================================================\n// " + name + "\n//=========================================================")
        for overload in overloads:
            idx = 0
            while idx < len(overload.split('\n')):
                if overload.split('\n')[idx].strip() == '' or overload.split('\n')[idx].strip().startswith('//'):
                    idx += 1
                else:
                    break
            out_lines.append('\n'.join(overload.split('\n')[idx:]))
            out_lines.append("")

with open(file_path, 'w', encoding='utf-8') as f:
    f.write('\n'.join(out_lines))

print("Reordering complete.")
