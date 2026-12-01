from pathlib import Path
import tempfile

project=Path.cwd()
test_file=project/'extensions/tests/native_extension.py'
reports=project/'cache-trace'
reports.mkdir()
builder=(project/'extensions/build.py').read_text()
needle='headers = header_hash.hexdigest()'
builder=builder.replace(needle,needle+f"""
with (Path({str(reports)!r}) / f"{{os.getpid():08d}}-{{args.action}}.txt").open("w") as trace:
    print(headers, object_work, build_id, file=trace)
    print(*(os.environ.get(k, '') for k in ('OMPI_CXX', 'MPICH_CXX', 'I_MPI_CXX')), file=trace)
    for header in sorted((root / "src").rglob("*")):
        if header.suffix in (".h", ".hpp", ".inl", ".tpp", ".cuh") and header.is_file() and not (header.parent / ".tmpdir").is_file():
            print(hashlib.sha256(header.read_bytes()).hexdigest(),os.path.relpath(header, root / "src"),file=trace)
""")
identity=(project/'src/maketools/module-build-info').read_text()
identity=identity.replace('} | $hash | awk',f'}} | tee "{reports}/$(printf \'%08d\' "$$")-kernel.txt" | $hash | awk')
script=test_file.read_text()
needle='    declaration = tree / "src/refdist/module.yml"'
script=script.replace(needle,
  '    Path('+repr(str(reports/'source.path'))+').write_text(str(tree)+"\\n")\n'
  '    (tree / "extensions/build.py").write_text('+repr(builder)+')\n'
  '    (tree / "src/maketools/module-build-info").write_text('+repr(identity)+')\n'+needle)
script=script.replace('with tempfile.TemporaryDirectory(prefix="plumed-native-ext-") as directory:',
    'import contextlib\nwith contextlib.nullcontext(tempfile.mkdtemp(prefix="plumed-native-ext-")) as directory:')
exec(compile(script,str(test_file),'exec'),{"__file__":str(test_file)})
