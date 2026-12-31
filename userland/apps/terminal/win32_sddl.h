#pragma once
// SDDL conversion (advapi32): ConvertStringSecurityDescriptor-
// ToSecurityDescriptorW and SID string conversion. Included after
// win32_explorer_misc2.h (reuses its SID/ACL/SD helpers).
//
// Supported SDDL subset, parsed for real: O:/G: owner and group,
// D:/S: DACL/SACL with ACEs "(type;flags;rights;obj;inherit;
// account)", two-letter ace-type/flag/rights codes, hex rights,
// well-known account aliases and literal S-1-... SIDs. Anything
// outside that (conditional ACEs, resource attributes, unknown
// codes) fails with ERROR_INVALID_PARAMETER instead of producing
// a descriptor that does not mean what the string said.

#define W32_SDDL_API static W32_API __attribute__((used))
#define W32_SDDL_HELPER static __attribute__((used))

W32_SDDL_HELPER int w32_sddl_hexval(int ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}
// Parse an unsigned decimal at *pos; returns -1 when absent.
W32_SDDL_HELPER long w32_sddl_number(const unsigned short* text,
                                     int* pos) {
    long value = 0;
    int digits = 0;
    while (text[*pos] >= '0' && text[*pos] <= '9') {
        value = value * 10 + (text[*pos] - '0');
        if (value > 0xFFFFFFFFL) return -1;
        ++*pos;
        ++digits;
    }
    return digits ? value : -1;
}
// SID from "S-1-<authority>-<sub>..." into out (64 bytes max).
W32_SDDL_HELPER int w32_sddl_parse_sid(const unsigned short* text,
                                       int* pos, unsigned char* out,
                                       w32_u32* out_size) {
    int p = *pos;
    if (text[p] != 'S' || text[p + 1] != '-') return 0;
    p += 2;
    long revision = w32_sddl_number(text, &p);
    if (revision != 1 || text[p] != '-') return 0;
    ++p;
    long authority = w32_sddl_number(text, &p);
    if (authority < 0 || authority > 0xFFFFFFFFL) return 0;
    w32_u32 sub[15];
    int count = 0;
    while (text[p] == '-') {
        ++p;
        long value = w32_sddl_number(text, &p);
        if (value < 0 || count >= 15) return 0;
        sub[count++] = (w32_u32)value;
    }
    w32_u32 size = 64;
    // Authority is 48-bit big-endian in the SID; the builder only
    // takes the last byte, which covers every authority in use
    // here (0,1,2,3,5,15,16). Reject larger ones honestly.
    if (authority > 255) return 0;
    if (!w32_m2_sid_build(out, &size, (unsigned char)authority, sub,
                          count))
        return 0;
    *out_size = size;
    *pos = p;
    return 1;
}
// Well-known two-letter SDDL account aliases -> WELL_KNOWN_SID_TYPE.
W32_SDDL_HELPER int w32_sddl_alias_type(char a, char b) {
    static const struct { char code[2]; int type; } aliases[] = {
        {{'W', 'D'}, 1},  // Everyone
        {{'C', 'O'}, 3},  // Creator Owner
        {{'C', 'G'}, 4},  // Creator Group
        {{'S', 'Y'}, 22}, // Local System
        {{'L', 'S'}, 23}, // Local Service
        {{'N', 'S'}, 24}, // Network Service
        {{'B', 'A'}, 26}, // Builtin Administrators
        {{'B', 'U'}, 27}, // Builtin Users
        {{'B', 'G'}, 28}, // Builtin Guests
        {{'P', 'U'}, 29}, // Power Users
        {{'B', 'O'}, 33}, // Backup Operators
        {{'R', 'D'}, 36}, // Remote Desktop Users
        {{'A', 'U'}, 17}, // Authenticated Users
        {{'A', 'N'}, 13}, // Anonymous
        {{'I', 'U'}, 11}, // Interactive
        {{'N', 'U'}, 9},  // Network
        {{'S', 'U'}, 12}, // Service
        {{'P', 'S'}, 16}, // Self
        {{'R', 'C'}, 18}, // Restricted Code
        {{'W', 'R'}, 80}, // Local logon (write-restricted approx)
        {{'A', 'C'}, 84}, // All app packages
        {{'L', 'W'}, 66}, // Low integrity
        {{'M', 'E'}, 67}, // Medium integrity
        {{'M', 'P'}, 79}, // Medium-plus integrity
        {{'H', 'I'}, 68}, // High integrity
        {{'S', 'I'}, 69}, // System integrity
    };
    for (unsigned i = 0; i < sizeof(aliases) / sizeof(aliases[0]); ++i)
        if (aliases[i].code[0] == a && aliases[i].code[1] == b)
            return aliases[i].type;
    return -1;
}
// Account field: alias or literal SID. Advances *pos past it.
W32_SDDL_HELPER int w32_sddl_parse_account(const unsigned short* text,
                                           int* pos,
                                           unsigned char* out,
                                           w32_u32* out_size) {
    if (text[*pos] == 'S' && text[*pos + 1] == '-')
        return w32_sddl_parse_sid(text, pos, out, out_size);
    int type = w32_sddl_alias_type((char)text[*pos],
                                   (char)text[*pos + 1]);
    if (type < 0) return 0;
    w32_u32 size = 64;
    if (!w32_CreateWellKnownSid(type, (const void*)0, out, &size))
        return 0;
    *out_size = size;
    *pos += 2;
    return 1;
}
W32_SDDL_HELPER int w32_sddl_ace_type(char a, char b) {
    if (a == 'A' && b == 0) return 0;  // ACCESS_ALLOWED
    if (a == 'D' && b == 0) return 1;  // ACCESS_DENIED
    if (a == 'O' && b == 'A') return 5;  // ALLOWED_OBJECT
    if (a == 'O' && b == 'D') return 6;  // DENIED_OBJECT
    if (a == 'A' && b == 'U') return 2;  // SYSTEM_AUDIT
    if (a == 'A' && b == 'L') return 3;  // SYSTEM_ALARM
    if (a == 'M' && b == 'L') return 0x11; // SYSTEM_MANDATORY_LABEL
    return -1;
}
W32_SDDL_HELPER int w32_sddl_ace_flags(const unsigned short* text,
                                       int* pos, w32_u32* flags) {
    *flags = 0;
    while (text[*pos] && text[*pos] != ';') {
        char a = (char)text[*pos], b = (char)text[*pos + 1];
        w32_u32 bit;
        if (a == 'O' && b == 'I') bit = 0x01;       // OBJECT_INHERIT
        else if (a == 'C' && b == 'I') bit = 0x02;  // CONTAINER_INHERIT
        else if (a == 'N' && b == 'P') bit = 0x04;  // NO_PROPAGATE
        else if (a == 'I' && b == 'O') bit = 0x08;  // INHERIT_ONLY
        else if (a == 'I' && b == 'D') bit = 0x10;  // INHERITED
        else if (a == 'S' && b == 'A') bit = 0x40;  // SUCCESSFUL_ACCESS
        else if (a == 'F' && b == 'A') bit = 0x80;  // FAILED_ACCESS
        else return 0;
        *flags |= bit;
        *pos += 2;
    }
    return 1;
}
W32_SDDL_HELPER int w32_sddl_rights(const unsigned short* text,
                                    int* pos, w32_u32* mask) {
    *mask = 0;
    if (text[*pos] == '0' &&
        (text[*pos + 1] == 'x' || text[*pos + 1] == 'X')) {
        *pos += 2;
        int digits = 0;
        while (w32_sddl_hexval(text[*pos]) >= 0) {
            *mask = (*mask << 4) | (w32_u32)w32_sddl_hexval(text[*pos]);
            ++*pos;
            ++digits;
        }
        return digits > 0 && text[*pos] == ';';
    }
    static const struct { char code[2]; w32_u32 bit; } rights[] = {
        {{'G', 'A'}, 0x10000000u}, // GENERIC_ALL
        {{'G', 'R'}, 0x80000000u}, // GENERIC_READ
        {{'G', 'W'}, 0x40000000u}, // GENERIC_WRITE
        {{'G', 'X'}, 0x20000000u}, // GENERIC_EXECUTE
        {{'F', 'A'}, 0x001F01FFu}, // FILE_ALL_ACCESS
        {{'F', 'R'}, 0x00120089u}, // FILE_GENERIC_READ
        {{'F', 'W'}, 0x00120116u}, // FILE_GENERIC_WRITE
        {{'F', 'X'}, 0x001200A0u}, // FILE_GENERIC_EXECUTE
        {{'K', 'A'}, 0x000F003Fu}, // KEY_ALL_ACCESS
        {{'K', 'R'}, 0x00020019u}, // KEY_READ
        {{'K', 'W'}, 0x00020006u}, // KEY_WRITE
        {{'K', 'X'}, 0x00020019u}, // KEY_EXECUTE
        {{'D', 'E'}, 0x00010000u}, // DELETE
        {{'R', 'C'}, 0x00020000u}, // READ_CONTROL
        {{'W', 'D'}, 0x00040000u}, // WRITE_DAC
        {{'W', 'O'}, 0x00080000u}, // WRITE_OWNER
        {{'S', 'D'}, 0x00010000u}, // STANDARD_DELETE (alias of DE)
        {{'C', 'C'}, 0x00000001u}, {{'D', 'C'}, 0x00000002u},
        {{'L', 'C'}, 0x00000004u}, {{'S', 'W'}, 0x00000008u},
        {{'R', 'P'}, 0x00000010u}, {{'W', 'P'}, 0x00000020u},
        {{'D', 'T'}, 0x00000040u}, {{'L', 'O'}, 0x00000080u},
        {{'C', 'R'}, 0x00000100u},
        {{'N', 'W'}, 0x00000001u}, // mandatory label NO_WRITE_UP
        {{'N', 'R'}, 0x00000002u}, // NO_READ_UP
        {{'N', 'X'}, 0x00000004u}, // NO_EXECUTE_UP
    };
    while (text[*pos] && text[*pos] != ';') {
        char a = (char)text[*pos], b = (char)text[*pos + 1];
        int found = 0;
        for (unsigned i = 0; i < sizeof(rights) / sizeof(rights[0]);
             ++i) {
            if (rights[i].code[0] == a && rights[i].code[1] == b) {
                *mask |= rights[i].bit;
                found = 1;
                break;
            }
        }
        if (!found) return 0;
        *pos += 2;
    }
    return 1;
}
// One ACL section body: flag letters then ACEs. Builds the ACL
// into acl_out (capacity acl_cap); *acl_size gets bytes used.
W32_SDDL_HELPER int w32_sddl_parse_acl(const unsigned short* text,
                                       int* pos, unsigned char* acl_out,
                                       int acl_cap, w32_u32* acl_size,
                                       w32_u32* control_bits,
                                       int is_dacl) {
    // Section flags before the first '(' (P, AI, AR, ...).
    while (text[*pos] && text[*pos] != '(') {
        char a = (char)text[*pos], b = (char)text[*pos + 1];
        if (a == 'P') {
            *control_bits |= is_dacl ? 0x1000 : 0x2000; // *_PROTECTED
            ++*pos;
        } else if (a == 'A' && b == 'I') {
            *control_bits |= is_dacl ? 0x0400 : 0x0800; // *_AUTO_INHERITED
            *pos += 2;
        } else if (a == 'A' && b == 'R') {
            *control_bits |= is_dacl ? 0x0100 : 0x0200; // *_AUTO_INHERIT_REQ
            *pos += 2;
        } else {
            return 0;
        }
    }
    if (acl_cap < 8) return 0;
    struct W32M2Acl* acl = (struct W32M2Acl*)acl_out;
    w32_m2_zero(acl_out, 8);
    acl->revision = 2;
    int used = 8;
    int count = 0;
    while (text[*pos] == '(') {
        ++*pos;
        // ace type: one or two letters up to ';'
        char ta = (char)text[*pos];
        char tb = text[*pos + 1] == ';' ? 0 : (char)text[*pos + 1];
        int ace_type = w32_sddl_ace_type(ta, tb);
        if (ace_type < 0) return 0;
        *pos += tb ? 2 : 1;
        if (text[*pos] != ';') return 0;
        ++*pos;
        w32_u32 flags = 0, mask = 0;
        if (!w32_sddl_ace_flags(text, pos, &flags)) return 0;
        if (text[*pos] != ';') return 0;
        ++*pos;
        if (!w32_sddl_rights(text, pos, &mask)) return 0;
        if (text[*pos] != ';') return 0;
        ++*pos;
        // object GUID and inherited-object GUID: only empty is
        // supported (object ACEs need a GUID model we do not have).
        if (text[*pos] != ';') return 0;
        ++*pos;
        if (text[*pos] != ';') return 0;
        ++*pos;
        if (ace_type == 5 || ace_type == 6) return 0;
        unsigned char sid[64];
        w32_u32 sid_size = 0;
        if (!w32_sddl_parse_account(text, pos, sid, &sid_size))
            return 0;
        if (text[*pos] == ';') return 0; // conditional ACE: unsupported
        if (text[*pos] != ')') return 0;
        ++*pos;
        int ace_size = 8 + (int)sid_size;
        ace_size = (ace_size + 3) & ~3;
        if (used + ace_size > acl_cap) return 0;
        unsigned char* ace = acl_out + used;
        w32_m2_zero(ace, ace_size);
        ace[0] = (unsigned char)ace_type;
        ace[1] = (unsigned char)flags;
        ace[2] = (unsigned char)ace_size;
        ace[3] = (unsigned char)(ace_size >> 8);
        for (int i = 0; i < 4; ++i)
            ace[4 + i] = (unsigned char)(mask >> (i * 8));
        w32_m2_copy(ace + 8, sid, (int)sid_size);
        used += ace_size;
        ++count;
    }
    acl->size = (unsigned short)used;
    acl->ace_count = (unsigned short)count;
    *acl_size = (w32_u32)used;
    return 1;
}
W32_SDDL_API int w32_ConvertStringSecurityDescriptorToSecurityDescriptorW(
    const unsigned short* text, w32_u32 revision, void** sd_out,
    w32_u32* sd_size) {
    if (sd_out) *sd_out = (void*)0;
    if (!text || !sd_out || revision != 1)
        return w32_m2_fail(87); // ERROR_INVALID_PARAMETER
    unsigned char owner[64], group[64];
    unsigned char dacl[2048], sacl[2048];
    w32_u32 owner_size = 0, group_size = 0;
    w32_u32 dacl_size = 0, sacl_size = 0;
    w32_u32 control = 0x8000; // SE_SELF_RELATIVE
    int pos = 0;
    while (text[pos]) {
        char section = (char)text[pos];
        if (text[pos + 1] != ':') return w32_m2_fail(87);
        pos += 2;
        if (section == 'O' || section == 'G') {
            w32_u32 size = 0;
            unsigned char* dest = section == 'O' ? owner : group;
            if (!w32_sddl_parse_account(text, &pos, dest, &size))
                return w32_m2_fail(87);
            if (section == 'O') owner_size = size;
            else group_size = size;
        } else if (section == 'D' || section == 'S') {
            int is_dacl = section == 'D';
            w32_u32 size = 0;
            if (!w32_sddl_parse_acl(
                    text, &pos, is_dacl ? dacl : sacl,
                    is_dacl ? (int)sizeof(dacl) : (int)sizeof(sacl),
                    &size, &control, is_dacl))
                return w32_m2_fail(87);
            if (is_dacl) {
                dacl_size = size;
                control |= 0x0004; // SE_DACL_PRESENT
            } else {
                sacl_size = size;
                control |= 0x0010; // SE_SACL_PRESENT
            }
        } else {
            return w32_m2_fail(87);
        }
    }
    // Self-relative layout: 20-byte header, then components.
    w32_u32 total = 20 + owner_size + group_size + sacl_size +
                    dacl_size;
    unsigned char* sd = (unsigned char*)w32_alloc((int)total, 1);
    if (!sd) return w32_m2_fail(8); // ERROR_NOT_ENOUGH_MEMORY
    sd[0] = 1; // revision
    sd[2] = (unsigned char)control;
    sd[3] = (unsigned char)(control >> 8);
    const unsigned char* parts[4] = {owner, group, sacl, dacl};
    w32_u32 sizes[4] = {owner_size, group_size, sacl_size, dacl_size};
    w32_u32 offset = 20;
    for (int i = 0; i < 4; ++i) {
        w32_u32 field = sizes[i] ? offset : 0;
        for (int b = 0; b < 4; ++b)
            sd[4 + i * 4 + b] = (unsigned char)(field >> (b * 8));
        if (sizes[i]) {
            w32_m2_copy(sd + offset, parts[i], (int)sizes[i]);
            offset += sizes[i];
        }
    }
    *sd_out = sd;
    if (sd_size) *sd_size = total;
    return 1;
}

W32_SDDL_HELPER int w32_sddl_format_u32(char* out, w32_u32 value) {
    char digits[12];
    int nd = 0, pos = 0;
    if (value == 0) digits[nd++] = '0';
    while (value) {
        digits[nd++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (nd) out[pos++] = digits[--nd];
    return pos;
}
W32_SDDL_API int w32_ConvertSidToStringSidW(const void* sid,
                                            unsigned short** out) {
    if (out) *out = (unsigned short*)0;
    if (!out || !w32_IsValidSid(sid)) return w32_m2_fail(87);
    const unsigned char* bytes = (const unsigned char*)sid;
    int count = bytes[1];
    char text[256];
    int pos = 0;
    // "S-<rev>-<authority>" then "-<sub>" each, decimal.
    text[pos++] = 'S';
    text[pos++] = '-';
    pos += w32_sddl_format_u32(text + pos, bytes[0]);
    text[pos++] = '-';
    w32_u32 authority = bytes[7];
    pos += w32_sddl_format_u32(text + pos, authority);
    for (int i = 0; i < count; ++i) {
        w32_u32 value = 0;
        for (int b = 3; b >= 0; --b)
            value = (value << 8) | bytes[8 + i * 4 + b];
        text[pos++] = '-';
        pos += w32_sddl_format_u32(text + pos, value);
    }
    text[pos] = 0;
    unsigned short* wide =
        (unsigned short*)w32_alloc((pos + 1) * 2, 0);
    if (!wide) return w32_m2_fail(8);
    for (int i = 0; i <= pos; ++i) wide[i] = (unsigned char)text[i];
    *out = wide;
    return 1;
}
W32_SDDL_API int w32_ConvertStringSidToSidW(const unsigned short* text,
                                            void** sid_out) {
    if (sid_out) *sid_out = (void*)0;
    if (!text || !sid_out) return w32_m2_fail(87);
    int pos = 0;
    unsigned char sid[64];
    w32_u32 size = 0;
    if (!w32_sddl_parse_sid(text, &pos, sid, &size) || text[pos] != 0)
        return w32_m2_fail(87);
    unsigned char* copy = (unsigned char*)w32_alloc((int)size, 0);
    if (!copy) return w32_m2_fail(8);
    w32_m2_copy(copy, sid, (int)size);
    *sid_out = copy;
    return 1;
}
