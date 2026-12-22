# Prints the Android NDK version a Qt for Android install was built with, read from its modules/Core.json.
# Qt has stored it under different keys over the years, so look for any NDK version-shaped value.
import json, re, sys

text = open(sys.argv[1]).read()

def walk(node, path=""):
    if isinstance(node, dict):
        for k, v in node.items():
            yield from walk(v, path + "/" + k)
    elif isinstance(node, list):
        for v in node:
            yield from walk(v, path)
    elif isinstance(node, str):
        yield path, node

found = [v for p, v in walk(json.loads(text)) if "ndk" in p.lower() and re.fullmatch(r"\d+\.\d+\.\d{6,}", v)]
if not found:
    found = re.findall(r"\b(\d{2}\.\d\.\d{7,})\b", text)
if not found:
    sys.exit("No NDK version in " + sys.argv[1] + ":\n" + text[:3000])
print(found[0])
