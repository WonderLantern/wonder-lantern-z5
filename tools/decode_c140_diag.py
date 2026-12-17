"""Decode the C140 manual diagnostic summary. Only the first sector is data."""
import json
import struct
import sys
from pathlib import Path

FIELDS = """magic version bytes uptime_ms requests settings_errors saves present
px_state shots shots_done err_stage err_code last_9207_code busy_retries merge_rc
merge_ms pre_folder pre_nef out_folder last_nef wait_nef_ms total_ms restore_rc
d7_center_rc d7_resends folder_readback merge_on lp_enabled lp_state lp_error lp_saved
last_photo last_movie mp4_bytes pc1_rc d1a6_rc e25_rc lv_prep_rc lv_start_rc
prechk start_rc end_rc switch_ms lp_merge_ms lp_total_ms write_flags sequence""".split()


def decode(data):
    if len(data) != 262144:
        raise ValueError('Expected a 256 KiB record')
    w = struct.unpack_from('<128I', data)
    if w[:3] != (0x4744355A, 140, 512):
        raise ValueError('Empty slot or different record format')
    h = 2166136261
    for v in w[:127]:
        h = ((h ^ v) * 16777619) & 0xffffffff
    if h != w[127]:
        raise ValueError('Checksum mismatch')
    result = dict(zip(FIELDS, w))
    result.update(folder=w[120], slot=w[121], frame_ms=[
        dict(zip(('shift','release','wait'),w[i:i+3])) for i in range(48,48+min(w[10],24)*3,3)])
    result['pixel_error'] = 'E%02X' % (w[12] & 255) if w[12] else None
    result['release_reply'] = hex(w[13])
    return result


if __name__ == '__main__':
    for f in sys.argv[1:]:
        print(json.dumps(decode(Path(f).read_bytes()), indent=2))
