"""Technical values explicitly reviewed in list cells; no broad acronym rule."""
PROTOCOLS = {
    'HOPOPTS', 'ICMP', 'IGMP', 'GGP', 'ST', 'CBT', 'EGP', 'IGP', 'PUP', 'IDP', 'RDP',
    'ROUTING', 'FRAGMENT', 'ESP', 'AH', 'ICMPv6', 'DSTOPTS', 'ND', 'ICLFXBM', 'PIM',
    'PGM', 'L2TP', 'SCTP', 'IPSEC', 'IPSECOFFLOAD', 'WNV', 'RAW',
}
ARCHITECTURES = {'x86', 'x64', 'ARM', 'ARM64', 'x86 (CHPE)', 'x64 (ARM64X)', 'ARM64 (ARM64X)',
                 'Windows 10', 'Windows 8.1', 'Windows 8',
                 'Windows 7', 'Windows Vista', 'Windows XP', 'Windows', 'OS/2', 'POSIX', 'XF Guard'}
RELOCATIONS = {'ABS', 'HIGH', 'LOW', 'HIGHLOW', 'DIR64', 'MOV32', 'MOV32(T)'}
FORMATS = {'WDDM %lu.%lu', '%I64u MHz', '%.1f°F (%lu°C)', '%lu°C', '%s/s (%s)', '%ux%u@%u'}
UNITS = {'°F', '°C', 'RPM', 'mtCO2e', 'gCO2e', 'uJ', 'nJ', 'mW*s', 'J', 'Wh', '/s'}


def technical_display(relative, value):
    if relative == 'SystemInformer/floatingball.c' and value in {'CPU ', 'RAM ', 'CPU --', 'RAM --'}:
        return 'Floating monitor uses CPU/RAM metric identifiers, numeric percentages and a no-sample placeholder; preserve these technical labels.'
    if relative == 'SystemInformer/memsrcht.c' and value in {'Unicode', 'ANSI'}:
        return 'Encoding tag for a matched memory string; preserve technical encoding identity.'
    if value.strip() in UNITS:
        return 'Physical/statistical unit fragment; preserve the exact unit and whitespace.'
    if value in {'NULL', 'true', 'false', 'True', 'False'}:
        return 'Typed pointer/boolean value; preserve literal representation.'
    if value in FORMATS:
        return 'Numeric/version/unit format; preserve specifiers and unit symbols.'
    if relative == 'plugins/ExtendedTools/fwtab.c' and value in PROTOCOLS:
        return 'IP protocol designator selected from the protocol number; preserve its registered name.'
    if relative in {'SystemInformer/proctree.c', 'SystemInformer/modlist.c'} and value in ARCHITECTURES:
        return 'Operating-system/architecture/security technology name; preserve its technical spelling.'
    if relative == 'plugins/HardwareDevices/diskdetails.c' and value in {'NTFS', 'FAT', 'ReFS'}:
        return 'Filesystem format name; preserve technical identity.'
    if relative == 'tools/peview/perelocprp.c' and value in RELOCATIONS:
        return 'PE relocation type abbreviation; preserve technical identity.'
    return ''
