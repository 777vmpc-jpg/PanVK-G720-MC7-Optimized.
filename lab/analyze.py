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
    bc = values(r'BC GPU decode recorded .*?uploads=(\d+)', driver, int)
    errors = values(r'BC GPU decode recorded .*?errors=(\d+)', driver, int)
    astc_rejected = values(r'ASTC-only runtime .*?rejected=(\d+)', driver, int)
    faults = values(r'(?:process_majflt|major_faults)=(\d+)', driver, int)
    cache = values(r'image cache limit \d+ MiB[^\n]*?images (\d+) MiB', host, int)
    cache += values(r'\bimages (\d+) MiB', host, int)
    return dict(windows=len(windows), median_window_fps=mid(windows), last_window_fps=windows[-1] if windows else None,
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
    for k in ('decoded_errors_sampled_max','astc_rejections_sampled_max'):
        if (candidate[k] or 0) > (base[k] or 0): findings.append(k)
    if base['astc_uploads_sampled_max'] and not candidate['astc_uploads_sampled_max'] and candidate['decoded_uploads_sampled_max']:
        findings.append('ASTC telemetry lost while decoded uploads present')
    if min(base['windows'],candidate['windows']) >= 5:
        b,c=base['median_window_fps'],candidate['median_window_fps']
        if b and c < b*0.9: findings.append('median window FPS fell >10%')
    sufficient = all(x['astc_uploads_sampled_max'] is not None or x['decoded_uploads_sampled_max'] is not None for x in (base,candidate))
    return dict(mode='matched' if matched else 'unmatched_observation', findings=findings,
                verdict=('FAIL' if findings else 'PASS') if matched and sufficient and min(base['windows'],candidate['windows'])>=5 else 'INCONCLUSIVE')

def selftest():
    host='\n'.join(['[dm] [vk] pace up to frame 100 (5.0 s): interval 1 100 %; 50.0 fps; GPU busy p50/p90 10.0/15.0 ms, replay recording 12.0 ms a frame; window 60 fps']*6)
    b=summarize(host,'ASTC-only runtime uploads=100 rejected=0\nP23 memory available_mib=800 major_faults=20')
    c=summarize(host.replace('50.0 fps','15.0 fps'),'BC GPU decode recorded fmt=137 uploads=200 errors=0')
    assert b['median_window_fps']==50 and b['astc_uploads_sampled_max']==100
    assert compare(b,c,True)['verdict']=='FAIL'
    assert compare(b,c)['verdict']=='INCONCLUSIVE'
    assert compare(b,b,True)['verdict']=='PASS'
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
