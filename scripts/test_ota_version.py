"""Compile the actual firmware version parser and check legacy/future version rows."""
import json
import pathlib
import re
import subprocess
import tempfile
import os

root = pathlib.Path(__file__).resolve().parents[1]
source = (root / 'ECUBE_Engine/OTA.cpp').read_text()
functions = []
for name in ('eq', 'versionValid'):
    matches = re.findall(r'^bool ' + name + r'\([^\n]*\}\s*$', source, re.M)
    assert len(matches) == 1, f'Cannot uniquely extract {name}'
    functions.append(matches[0])

rows = json.loads(json.loads((root / 'ota/versions.json').read_text())['payload'])['versions']
row_checks = '\n'.join(f'    assert(versionValid({json.dumps(row["version"])}, {row["build"]}u));' for row in rows)
header = (root / 'ECUBE_Engine/Version.h').read_text()
version = re.search(r'^#define ECUBE_VERSION "([0-9.]+)"$', header, re.M).group(1)
build = int(re.search(r'^#define ECUBE_BUILD (\d+)$', header, re.M).group(1))
code = '#include <cassert>\n#include <cstdint>\n#include <cstdio>\n#include <cstring>\n' + '\n'.join(functions) + '\n'
code += r'''
int main() {
    assert(versionValid("0.65",65));
    assert(versionValid("0.74",74));
    assert(versionValid("0.75",75));
    assert(versionValid("0.99",99));
    assert(versionValid("1.0",100));
    assert(versionValid("1.1",101));
    assert(versionValid("1.10",110));
    assert(versionValid("2.0",200));
    assert(versionValid("21474836.47",2147483647u));
    assert(!versionValid("0.100",100));
    assert(!versionValid("0.101",101));
    assert(!versionValid("1.00",100));
    assert(!versionValid("1.01",101));
    assert(!versionValid("v1.0",100));
    assert(!versionValid("1.0",101));
    assert(!versionValid("0.74",75));
    assert(!versionValid(nullptr,100));
    assert(!versionValid("",100));
    char expected[24];
    for (uint32_t b=65;b<10000;++b) {
        snprintf(expected,sizeof expected,"%lu.%lu",(unsigned long)(b/100),(unsigned long)(b%100));
        assert(versionValid(expected,b));
        if(b<100) {
            snprintf(expected,sizeof expected,"0.%lu",(unsigned long)b);
            assert(versionValid(expected,b));
        }
    }
'''
code += row_checks + f'\n    assert(versionValid({json.dumps(version)}, {build}u));\n'
code += '    puts("OTA version parser regression passed");\n}\n'
with tempfile.TemporaryDirectory() as tmp:
    cpp = pathlib.Path(tmp) / 'test.cpp'
    exe = pathlib.Path(tmp) / ('test.exe' if os.name == 'nt' else 'test')
    cpp.write_text(code)
    subprocess.run(['g++', '-std=c++11', '-Wall', '-Wextra', '-Werror', str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
