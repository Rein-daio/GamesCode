import json
import re

log_file = r"C:\Users\fyoup\.gemini\antigravity\brain\765f7f9c-10b6-4aec-91ba-ea918c53a6f3\.system_generated\logs\overview.txt"
output_file = r"C:\Users\fyoup\Desktop\KDFramework2.0\KDFW2\Application\Src\1_Framework\Component\KdOsmComponent_Recovered.cpp"

lines_dict = {}

with open(log_file, "r", encoding="utf-8") as f:
    for line in f:
        try:
            data = json.loads(line)
            if data.get("source") == "SYSTEM" and "tool_responses" in data:
                for response in data["tool_responses"]:
                    if response["name"] == "view_file" and "KdOsmComponent.cpp" in response.get("output", ""):
                        # Parse the output
                        output = response["output"]
                        for out_line in output.split('\n'):
                            m = re.match(r'^(\d+): (.*)', out_line)
                            if m:
                                line_num = int(m.group(1))
                                code = m.group(2)
                                lines_dict[line_num] = code
        except Exception as e:
            pass

if not lines_dict:
    print("No lines recovered from JSON.")
else:
    max_line = max(lines_dict.keys())
    print(f"Recovered {len(lines_dict)} lines, up to line {max_line}")
    with open(output_file, "w", encoding="utf-8") as f:
        for i in range(1, max_line + 1):
            if i in lines_dict:
                f.write(lines_dict[i] + "\n")
            else:
                f.write("\n")
    print("Written to " + output_file)
