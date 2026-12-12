#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""检查源码和文档编码，或将已知旧编码转换为 UTF-8。

默认输出无 BOM 的 UTF-8；MSVC 构建已启用 /utf-8。
转码无法恢复已经丢失的字符，此类文本仅报告，需查历史或人工修复。

用法：
  python tools/convert_encoding.py --check
  python tools/convert_encoding.py --dry-run
  python tools/convert_encoding.py --source-encoding gb18030
  python tools/convert_encoding.py --root other_sources
  python tools/convert_encoding.py --bom  # 兼容需要 BOM 的旧工具

默认不扫描第三方依赖和构建产物。西文旧文件应显式指定 cp1252，
不要把所有非 UTF-8 文件都假定为 GBK。
"""
import argparse
import codecs
import os
from pathlib import Path
import sys

TEXT_EXT = {'.h', '.hpp', '.hxx', '.c', '.cc', '.cpp', '.cxx', '.md',
            '.rst', '.txt', '.rc', '.json', '.cmake', '.py', '.pyi',
            '.yaml', '.yml', '.toml', '.ini', '.cfg', '.sh', '.ps1'}
DEFAULT_ROOTS = ['application', 'docs', 'tools']
DEFAULT_FILES = ['CMakeLists.txt', 'CMakeSettings.json', 'README.md', 'LICENSE',
                 '.gitignore', '.gitattributes', '.editorconfig']
EXCLUDED_DIRS = {'include', 'third_party', 'build', '.git', '__pycache__'}
# 使用转义，避免检查器自己的源码被识别为损坏文本。
DAMAGE_MARKERS = ('\ufffd', '\u951f\u65a4\u62f7')


def detect_encoding(path, source_encoding='gb18030'):
    """严格解码，返回 (编码名或 'other', 原始字节)。"""
    raw = Path(path).read_bytes()
    if raw.startswith((codecs.BOM_UTF32_LE, codecs.BOM_UTF32_BE)):
        encoding = 'utf-32'
    elif raw.startswith((codecs.BOM_UTF16_LE, codecs.BOM_UTF16_BE)):
        encoding = 'utf-16'
    elif raw.startswith(codecs.BOM_UTF8):
        encoding = 'utf-8-sig'
    else:
        try:
            raw.decode('utf-8')
            return 'utf-8', raw
        except UnicodeDecodeError:
            encoding = source_encoding
    try:
        raw.decode(encoding)
    except UnicodeDecodeError:
        return 'other', raw
    return encoding, raw


def collect_files(roots, extra_files):
    files = set()
    for root in roots:
        if not os.path.isdir(root):
            continue
        for directory, dirs, names in os.walk(root):
            dirs[:] = [d for d in dirs if d not in EXCLUDED_DIRS
                       and not d.startswith('build-')]
            for name in names:
                if Path(name).suffix.lower() in TEXT_EXT:
                    files.add(os.path.join(directory, name))
    files.update(p for p in extra_files if os.path.isfile(p))
    return sorted(files)


def main():
    parser = argparse.ArgumentParser(description='检查或转换源码、文档的 UTF-8 编码')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--check', action='store_true', help='只检查；发现问题时返回非零状态')
    mode.add_argument('--dry-run', action='store_true', help='预览转码，不写入文件')
    bom = parser.add_mutually_exclusive_group()
    bom.add_argument('--bom', action='store_true', help='输出带 BOM 的 UTF-8')
    bom.add_argument('--no-bom', action='store_true', help='输出无 BOM 的 UTF-8（默认）')
    parser.add_argument('--source-encoding', default='gb18030', help='旧文件原编码（默认 gb18030）')
    parser.add_argument('--root', action='append', default=[], help='追加扫描目录，可多次指定')
    args = parser.parse_args()
    try:
        codecs.lookup(args.source_encoding)
    except LookupError:
        parser.error(f'未知编码：{args.source_encoding}')

    files = collect_files(DEFAULT_ROOTS + args.root, DEFAULT_FILES)
    converted = invalid = damaged = 0
    for path in files:
        encoding, raw = detect_encoding(path, args.source_encoding)
        if encoding == 'other':
            print(f'[unknown] {path}')
            invalid += 1
            continue
        text = raw.decode(encoding)
        if any(marker in text for marker in DAMAGE_MARKERS):
            print(f'[damaged] {path}: 文本已经损坏，需人工修复')
            damaged += 1
            continue
        if args.check:
            if encoding not in ('utf-8', 'utf-8-sig'):
                print(f'[non-utf8] {path}: {encoding}')
                invalid += 1
            continue
        output = text.encode('utf-8-sig' if args.bom else 'utf-8')
        if output != raw:
            print(f'[convert] {path}: {encoding} -> UTF-8')
            converted += 1
            if not args.dry_run:
                Path(path).write_bytes(output)
    print(f'扫描 {len(files)} 个文件，转换 {converted}，编码问题 {invalid}，损坏文本 {damaged}')
    return 1 if invalid or damaged else 0


if __name__ == '__main__':
    sys.exit(main())
