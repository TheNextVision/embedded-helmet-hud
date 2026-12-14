"""S3 pre-build check: fail before shipping stale web/effect assets; no npm needed."""
import gzip, importlib.util, json, pathlib

Import('env')
root = pathlib.Path(env.subst('$PROJECT_DIR'))
spec = importlib.util.spec_from_file_location('helmet_web_pack', root/'scripts/pack_web.py')
pack_module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack_module)
try:
    config = json.loads((root/'web/eyes.json').read_text())
    assert (root/'src/mask/eyes/eyes_sequence_generated.hpp').read_text() == pack_module.eye_header(config), 'stale startup sequence'
    manifest = json.loads((root/'web-manifest.json').read_text())
    assert sum(item['gzip'] for item in manifest) < 1024*1024, 'mobile asset budget'
    assert {item['path'] for item in manifest} == {'/'+p.relative_to(root/'web').as_posix() for p in (root/'web').rglob('*') if p.is_file()}, 'stale manifest'
    for item in manifest:
        relative = item['path'].lstrip('/')
        source = (root/'web'/relative).read_bytes()
        packed = (root/'data'/(relative+'.gz')).read_bytes()
        assert len(packed)==item['gzip'] and len(source)==item['raw'], relative
        assert gzip.decompress(packed)==source, relative
except (OSError, ValueError, AssertionError) as exc:
    raise RuntimeError('Web assets are stale or missing. Run: python scripts/pack_web.py ('+str(exc)+')') from exc
print('[web] Offline sources, packed files and firmware effects match.')
