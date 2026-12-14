#!/usr/bin/env python3
"""Offline MC7 host/driver log summary. No game assets or network required."""
import argparse, json, re, statistics, zipfile
from pathlib import Path

def read_host(path):
    if not zipfile.is_zipfile(path):
        return Path(path).read_text(errors='replace')
    with zipfile.ZipFile(path) as z:
        logs = [x for x in z.infolist() if x.filename.endswith('.log') and not x.is_dir()]
        if len(logs) != 1 or logs[0].file_size > 64 * 1024 * 1024:
            raise ValueError('Expected one .log member, <=64 MiB')
        return z.read(logs[0]).decode(errors='replace')

def values(pattern, text, cast=float):
    return [cast(x) for x in re.findall(pattern, text, re.M)]

def summarize(host, driver):
    pace = [s for s in host.splitlines() if '[vk] pace up to frame' in s and 'window 0 fps' not in s]
    windows = values(r'; ([\d.]+) fps;', '\n'.join(pace))
    gpu = values(r'GPU busy p50/p90 [\d.]+/([\d.]+) ms', '\n'.join(pace))
    replay = values(r'replay recording ([\d.]+) ms a frame', '\n'.join(pace))
    long = values(r'\[longframe\].*?whole frame ([\d.]+) ms', host)
    def peak(seq): return max(seq, default=None)
    def mid(seq): return round(statistics.median(seq), 2) if seq else None
    mem = values(r'available_mib=(\d+)', driver, int) + values(r'MemAvailable (\d+) MiB', host, int)
    astc = values(r'ASTC(?:-only runtime| mode=\d+) uploads=(\d+)', driver, int)
    bc = values(r'BC GPU decode recorded .*?uploads=(\d+)', driver, int) + values(r'P23 texture totals bc_uploads=(\d+)', driver, int)
    astc_enabled = values(r'PR118 ASTC LDR=([01])', driver, int)
    # P23 etc_uploads historically counts both ASTC and ETC; do not label
    # those aggregate counters ASTC without explicit format telemetry.
    compressed = values(r'P23 texture totals .*?etc_uploads=(\d+)', driver, int)
    errors = values(r'BC GPU decode recorded .*?errors=(\d+)', driver, int) + values(r'P23 texture totals .*?errors=(\d+)', driver, int)
    astc_rejected = values(r'ASTC-only runtime .*?rejected=(\d+)', driver, int)
    faults = values(r'(?:process_majflt|major_faults)=(\d+)', driver, int)
    cache = values(r'image cache limit \d+ MiB[^\n]*?images (\d+) MiB', host, int)
    cache += values(r'\bimages (\d+) MiB', host, int)
    def unique(pattern):
        found = sorted(set(re.findall(pattern, host, re.M)))
        return found[0] if len(found) == 1 else None
    return dict(engine_revision=unique(r'DM_BUILD_COMMIT=([0-9a-fA-F]+)'),
                title_id=unique(r'DM_TEMP=[^\n]*/([0-9A-Fa-f]{16})\s*$'),
                driver_id=unique(r'\bdriver ID (\d+)\b'),
                swapchain=unique(r'\[vk\] swapchain (\d+x\d+)'),
                pack_id=unique(r'\bPN_BUILD_ID=([0-9a-fA-F]+)'),
                native_aspect_plan=unique(r'main: aspect plan: \d+ words for the ([\d.]+) picture'),
                astc_enabled_any=bool(max(astc_enabled)) if astc_enabled else None,
                compressed_uploads_sampled_max=peak(compressed),
                windows=len(windows), median_window_fps=mid(windows), last_window_fps=windows[-1] if windows else None,
                tail_3_window_fps=windows[-3:], gpu_p90_window_median_ms=mid(gpu), replay_window_median_ms=mid(replay),
                max_logged_whole_frame_ms=peak(long), longframe_records=len(long), min_sampled_available_mib=min(mem, default=None),
                major_faults_sampled_max=peak(faults), astc_uploads_sampled_max=peak(astc), decoded_uploads_sampled_max=peak(bc),
                decoded_errors_sampled_max=peak(errors), astc_rejections_sampled_max=peak(astc_rejected), image_cache_sampled_max_mib=peak(cache),
                fatal_signal=bool(re.search(r'Fatal signal (?:6|11)\b|\bSIGSEGV\b', host)),
                device_lost_reported=bool(re.search(r'VK_ERROR_DEVICE_LOST', host+'\n'+driver)))

def compare(base, candidate, matched=False):
    findings=[]
    for k in ('fatal_signal','device_lost_reported'):
        if candidate[k] and not base[k]: findings.append(k)
    missing=[]
    for k in ('decoded_errors_sampled_max','astc_rejections_sampled_max'):
        x,y=base.get(k),candidate.get(k)
        if y is not None and y>0 and (x is None or y>x): findings.append(k)
        if x is not None and y is None: missing.append(k)
    if base.get('astc_uploads_sampled_max') and candidate.get('astc_enabled_any') is False and candidate.get('decoded_uploads_sampled_max'):
        findings.append('ASTC disabled with decoded uploads present')
    elif base.get('astc_uploads_sampled_max') and not candidate.get('astc_uploads_sampled_max'):
        missing.append('ASTC upload telemetry')
    if min(base['windows'],candidate['windows']) >= 5:
        b,c=base['median_window_fps'],candidate['median_window_fps']
        if b and c < b*0.9: findings.append('median window FPS fell >10%')
    if base.get('native_aspect_plan') and base.get('native_aspect_plan')!=candidate.get('native_aspect_plan'):
        findings.append('native aspect plan lost or changed (verify projection)')
        missing.append('projection mismatch')
    if base.get('pack_id') and base.get('pack_id')!=candidate.get('pack_id'):
        missing.append('pack_id mismatch')
    for k in ('engine_revision','title_id','driver_id','swapchain'):
        if not base.get(k) or not candidate.get(k): missing.append(k)
        elif base[k]!=candidate[k]: missing.append(k+' mismatch')
    sufficient = all(x.get('astc_uploads_sampled_max') is not None or x.get('decoded_uploads_sampled_max') is not None for x in (base,candidate))
    # A matching identity is necessary but does not prove matching scene,
    # cache, thermal, or resolution settings. The operator must confirm.
    eligible=matched and sufficient and not missing and min(base['windows'],candidate['windows'])>=5
    # Explicit ASTC disable may remove a counter. A positive regression
    # can still be rejected when identity and sample count agree.
    identity_ok=not any(k in ('engine_revision','title_id','driver_id','swapchain') or k.endswith(' mismatch') for k in missing)
    verdict='FAIL' if matched and identity_ok and findings and min(base['windows'],candidate['windows'])>=5 else ('PASS' if eligible else 'INCONCLUSIVE')
    return dict(mode='matched' if matched else 'unmatched_observation', findings=findings, missing_or_mismatch=missing, verdict=verdict)

def selftest():
    host='\n'.join(['[dm] [vk] pace up to frame 100 (5.0 s): interval 1 100 %; 50.0 fps; GPU busy p50/p90 10.0/15.0 ms, replay recording 12.0 ms a frame; window 60 fps']*6)
    # Synthetic log grammar only; no private capture committed.
    host='DM_BUILD_COMMIT=8d8214e74b60\nDM_TEMP=/test/0100C49025D3E000\n[vk] driver ID 9\n[vk] swapchain 854x1898\n'+host
    b=summarize(host,'PR118 ASTC LDR=0\nPR118 ASTC LDR=1\nASTC-only runtime uploads=100 rejected=0\nP23 memory available_mib=800 major_faults=20\nP23 texture totals bc_uploads=19 etc_uploads=110 errors=0')
    c=summarize(host.replace('50.0 fps','15.0 fps'),'PR118 ASTC LDR=0\nBC GPU decode recorded fmt=137 uploads=200 errors=0')
    assert b['decoded_uploads_sampled_max']==19 and b['compressed_uploads_sampled_max']==110
    assert 'ASTC disabled with decoded uploads present' in compare(b,c,True)['findings']
    assert compare(b,summarize(host.replace('854x1898','1280x720'),'ASTC-only runtime uploads=100 rejected=0'),True)['verdict']=='INCONCLUSIVE'
    assert compare(b,summarize(host,'BC GPU decode recorded fmt=137 uploads=200 errors=0'),True)['verdict']=='INCONCLUSIVE'
    assert b['median_window_fps']==50 and b['astc_uploads_sampled_max']==100
    assert compare(b,c,True)['verdict']=='FAIL'
    assert compare(b,c)['verdict']=='INCONCLUSIVE'
    assert compare(b,b,True)['verdict']=='PASS'
    wide=summarize(host+'\n[dm] main: aspect plan: 5 words for the 2.2222 picture','ASTC-only runtime uploads=100 rejected=0')
    assert 'native aspect plan lost or changed (verify projection)' in compare(wide,b,True)['findings']
    assert compare(wide,b,True)['verdict']=='INCONCLUSIVE'
    assert compare(summarize('', ''),b,True)['verdict']=='INCONCLUSIVE'
    assert compare(b,summarize(host,''),True)['verdict']=='INCONCLUSIVE'
    print('MC7 log parser and regression policy: PASS')

def main():
    p=argparse.ArgumentParser(); p.add_argument('--selftest',action='store_true'); p.add_argument('--host'); p.add_argument('--driver'); p.add_argument('--baseline'); p.add_argument('--matched',action='store_true'); p.add_argument('--output'); a=p.parse_args()
    if a.selftest: selftest(); return
    if not a.host or not a.driver: p.error('--host and --driver required')
    r=summarize(read_host(a.host),Path(a.driver).read_text(errors='replace'))
    if a.baseline: r['comparison']=compare(json.loads(Path(a.baseline).read_text()),r,a.matched)
    s=json.dumps(r,indent=2); print(s)
    if a.output: Path(a.output).write_text(s+'\n')
    if r.get('comparison',{}).get('verdict')=='FAIL': raise SystemExit(1)

if __name__=='__main__': main()
