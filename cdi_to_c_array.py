#!/usr/bin/env python3
"""Convert a CDI/FDI XML file into the C byte-array text block that
cdi_fdi_wizard.html's "Array" tab produces, without needing a browser.

Mirrors cdi_editor/cdi_view.html's _xmlToByteRows()/_renderMapArray() and
js/c_target.js's renderByteArray(), line for line.

Usage: python cdi_to_c_array.py path/to/CDI.xml [--preserve-whitespace] [--kind cdi|fdi]

With --layout it writes, instead of the array, a C header of the configuration space's layout
(cdi_layout.h): where each segment and each element directly in it starts, and where each segment
ends, worked out the way a configuration tool reads CDI.xml (origins, offsets, sizes, replications).
A node static_asserts its config_mem_t against it (node_backport_plan.md Phase 5, 2026-12-08):

    python cdi_to_c_array.py CDI.xml --layout -o cdi_layout.h
"""
import sys
import re
import argparse
import os
import xml.etree.ElementTree as ET


def is_printable(ch: str) -> bool:
    code = ord(ch)
    return 32 <= code <= 126


def xml_to_byte_rows(xml_text: str, preserve_whitespace: bool):
    rows = []
    for line in xml_text.splitlines():
        if line.strip() == '':
            continue
        if preserve_whitespace:
            bytes_ = [ord(c) for c in line if is_printable(c)]
            bytes_.append(0x0A)
            comment = line
        else:
            trimmed = line.strip()
            bytes_ = [ord(c) for c in trimmed if is_printable(c)]
            comment = trimmed
        rows.append((bytes_, comment))
    return rows


def render_byte_array(rows, kind='cdi'):
    lower = kind.lower()
    upper = lower.upper()
    lines = []
    total = 0

    lines.append(f'// {upper} byte array.')
    lines.append(f'// Paste this into the .{lower} field of the node_parameters_t struct')
    layout = 'configuration layout' if lower == 'cdi' else 'train function descriptions'
    lines.append(f"// in openlcb_user_config.c to define the node's {layout}.")
    lines.append('//')
    lines.append('// NOTE: THIS IS FOR CONVENIENCE OF THOSE MANUALLY BUILDING THEIR OPENLCB_USER_CONFIG.C FILE.')
    lines.append('')
    lines.append(f'.{lower} = {{')

    for bytes_, comment in rows:
        line = ''
        for b in bytes_:
            line += f'0x{b:02X}, '
            total += 1
        line += f'  // {comment}'
        lines.append(line)

    lines.append('},')
    lines.append('')
    lines.append(f'#define USER_{upper}_ARRAY_SIZE  {total}  // Total bytes including null terminator')

    return '\n'.join(lines), total


# ---- --layout: the configuration space as a configuration tool lays it out -----------------------

# The CDI elements that take memory (CDI standard, S-9.7.4.1), and the size of those with a default.
_MEMORY_ELEMENTS = ('group', 'int', 'string', 'eventid', 'float', 'action', 'blob')
_DEFAULT_SIZES = {'int': 1, 'eventid': 8, 'float': 4, 'action': 1}


def _local(tag):
    return tag.rsplit('}', 1)[-1]


def _name(e):
    for c in e:
        if _local(c.tag) == 'name' and c.text and c.text.strip():
            return c.text.strip()
    return None


def _number(e, attr, default):
    value = e.get(attr)
    return default if value is None else int(value, 0)


def _size(e):
    """Bytes one element takes: a group, its contents (each with its offset) times its replication."""
    tag = _local(e.tag)
    if tag == 'group':
        stride = 0
        for c in e:
            if _local(c.tag) in _MEMORY_ELEMENTS:
                stride += _number(c, 'offset', 0) + _size(c)
        return _number(e, 'replication', 1) * stride
    if tag == 'eventid':
        return 8
    size = e.get('size')
    if size is None:
        if tag not in _DEFAULT_SIZES:
            raise ValueError(f'<{tag}> {_name(e)!r} has no size')
        return _DEFAULT_SIZES[tag]
    return int(size, 0)


def _identifier(text):
    return re.sub(r'_+', '_', re.sub(r'[^A-Za-z0-9]', '_', text)).strip('_').upper()


def cdi_layout(xml_text, space=253):
    """[(segment name, origin, end, [(element name, address, end)])] for the segments in space."""
    root = ET.fromstring(xml_text.encode('utf-8'))
    layout = []
    for seg in root:
        if _local(seg.tag) != 'segment' or _number(seg, 'space', -1) != space:
            continue
        address = _number(seg, 'origin', 0)
        origin = address
        elements = []
        for c in seg:
            if _local(c.tag) not in _MEMORY_ELEMENTS:
                continue
            address += _number(c, 'offset', 0)
            size = _size(c)
            elements.append((_name(c), address, address + size))
            address += size
        layout.append((_name(seg), origin, address, elements))
    if not layout:
        raise ValueError(f'no segment in space {space}')
    return layout


def render_layout_header(layout, space, source, header='cdi_layout.h'):
    used = set()

    def unique(base):
        name = base
        n = 2
        while name in used:
            name = f'{base}_{n}'
            n += 1
        used.add(name)
        return name

    rows = []
    for i, (seg_name, origin, end, elements) in enumerate(layout):
        seg_id = unique('CDI_' + (_identifier(seg_name) if seg_name else f'SEGMENT_{i}'))
        rows.append(('', f'// Segment {seg_name or "(unnamed)"!s}: space {space}, origin {origin}, {end - origin} bytes'))
        rows.append((f'{seg_id}_ADDR', origin))
        for j, (el_name, address, _el_end) in enumerate(elements):
            el_id = unique(f'{seg_id}_' + (_identifier(el_name) if el_name else f'ELEMENT_{j}'))
            rows.append((f'{el_id}_ADDR', address))
        rows.append((f'{seg_id}_END', end))
        rows.append(('', ''))
    rows.append(('', f'// The end of the last segment in space {space}'))
    rows.append((f'CDI_SPACE_{space}_END', max(end for _n, _o, end, _e in layout)))

    width = max(len(r[0]) for r in rows) + 2
    lines = [
        '// ' + header + ' -- ' + source + "'s configuration space (" + str(space) + ') as a configuration tool lays it',
        '// out: where each segment and each element directly in it starts, and where each segment ends.',
        '//',
        '// Generated by LCC_RPiPico_Common/cdi_to_c_array.py --layout. Do not edit: regenerate it whenever',
        '// ' + source + ' changes, along with _cdi_data[] in openlcb_user_config.c:',
        '//   python cdi_to_c_array.py ' + source + ' --layout -o ' + header,
        '// config_mem_helper.cpp checks config_mem_t against it, so a struct that no longer matches the CDI',
        '// does not compile.',
        '',
        '#ifndef CDI_LAYOUT_H',
        '#define CDI_LAYOUT_H',
        '',
    ]
    for macro, value in rows:
        if not macro:
            lines.append(value)
        else:
            lines.append(f'#define {macro.ljust(width)}{value}')
    lines += ['', '#endif  // CDI_LAYOUT_H', '']
    return '\n'.join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('xml_path')
    ap.add_argument('--preserve-whitespace', action='store_true')
    ap.add_argument('--kind', default='cdi', choices=['cdi', 'fdi'])
    ap.add_argument('--layout', action='store_true',
                    help="write the configuration space's layout as a C header (cdi_layout.h) instead of the array")
    ap.add_argument('--space', type=int, default=253, help='with --layout: the memory space (default 253)')
    ap.add_argument('-o', '--output', help='write to this file instead of stdout')
    args = ap.parse_args()

    with open(args.xml_path, 'r', encoding='utf-8') as f:
        xml_text = f.read().strip()

    if args.layout:
        source = args.xml_path.replace('\\', '/').rsplit('/', 1)[-1]
        header = os.path.basename(args.output) if args.output else 'cdi_layout.h'
        text = render_layout_header(cdi_layout(xml_text, args.space), args.space, source, header)
        if args.output:
            with open(args.output, 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
            print(f'Wrote the layout of space {args.space} to {args.output}', file=sys.stderr)
        else:
            print(text, end='')
        return

    rows = xml_to_byte_rows(xml_text, args.preserve_whitespace)
    rows.append(([0x00], 'String terminating null'))

    text, total = render_byte_array(rows, args.kind)

    if args.output:
        with open(args.output, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
        print(f'Wrote {total} bytes to {args.output}', file=sys.stderr)
    else:
        print(text)


if __name__ == '__main__':
    main()
