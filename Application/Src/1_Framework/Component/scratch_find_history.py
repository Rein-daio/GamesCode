import os
import glob

appdata = os.environ.get('APPDATA')
if not appdata:
    appdata = r"C:\Users\fyoup\AppData\Roaming"

history_dir = os.path.join(appdata, "Code", "User", "History")

target_files = []

if os.path.exists(history_dir):
    # Walk through the directories
    for root, dirs, files in os.walk(history_dir):
        for file in files:
            filepath = os.path.join(root, file)
            try:
                # We expect the file size to be around 60KB+
                if os.path.getsize(filepath) > 50000:
                    with open(filepath, 'r', encoding='utf-8') as f:
                        content = f.read()
                        if "KdOsmComponent::CreateBuildingFromLodSet" in content and "CreateTerrainMesh" in content:
                            target_files.append((filepath, os.path.getmtime(filepath), len(content)))
            except:
                pass

target_files.sort(key=lambda x: x[1], reverse=True) # Sort by modified time descending

for f in target_files[:5]:
    print(f"Found: {f[0]} | Time: {f[1]} | Size: {f[2]}")

if target_files:
    # Print the first few lines of the most recent one to verify
    with open(target_files[0][0], 'r', encoding='utf-8') as f:
        print("\n--- Preview of most recent ---")
        lines = f.readlines()
        print("".join(lines[:20]))
else:
    print("No history files found matching the criteria.")
