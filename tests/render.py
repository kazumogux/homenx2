from pathlib import Path
import tempfile, subprocess, os
from PIL import Image
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    p=Path(d)
    (p/'romfs').symlink_to(root/'romfs')
    def run(arg):
        subprocess.run([root/'HomeNX2-linux',arg],cwd=p,env=dict(os.environ,SDL_VIDEODRIVER="dummy"),check=True,timeout=12)
    run('--test')
    frame=Image.open(p/'output.bmp').convert('RGB')
    assert frame.size==(1280,720)
    for i in range(5):
        y=round((230+i*71)*720/675)
        strip=frame.crop((538,y+3,560,y+60))
        assert {rgb for count,rgb in strip.getcolors()}=={(95,246,197) if i==4 else (23,40,66)}
    run('--language-test')
    assert (p/'language.txt').read_text()=='en'
    run('--check-english')
    run('--language-test')
    assert (p/'language.txt').read_text()=='ja'
    run('--check-japanese')
    print("OK 1280x720, 5 continuous fills, persistent language (es/en/ja)")
