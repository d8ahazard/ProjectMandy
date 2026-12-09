"""Require one clean local main and explicit worker integration before a build."""
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT, text=True).strip()

def check():
    # Only separately exported source trees use the public contributor gate.
    # The public verifier refuses private worker registries and engine trees,
    # so dropping a marker into this canonical checkout cannot relax its gate.
    if (ROOT/'source-publication.json').exists():
        from public_source import build_check
        return build_check(ROOT)[0]
    if git('branch', '--show-current') != 'main':
        raise ValueError('Candidate builds require the canonical main branch')
    if git('status', '--porcelain', '--untracked-files=all'):
        raise ValueError('Commit the whole integration before building; the repository is dirty')
    record = json.loads((ROOT/'integration/workers.json').read_text(encoding='utf-8'))
    if record.get('version') != 1:
        raise ValueError('Unknown integration manifest version')
    commits = []
    for task in record['tasks']:
        if task['status'] not in ('merged', 'excluded'):
            raise ValueError('Unfinished worker task: ' + task['name'])
        if task['status'] == 'excluded':
            if not task.get('reason'):
                raise ValueError('An exclusion requires an explicit reason: ' + task['name'])
            continue
        commit = task.get('integrated_commit')
        if not commit:
            raise ValueError('Missing integrated commit: ' + task['name'])
        commits.append(commit)
    # Resolve every recorded revision exactly, then check the same ancestry
    # requirement in one traversal. Hundreds of separate Git processes made
    # each unchanged build gate take minutes on Windows.
    if commits:
        resolved = subprocess.run(
            ['git', 'cat-file', '--batch-check=%(objectname) %(objecttype)'],
            input=''.join(commit + '^{commit}\n' for commit in commits),
            cwd=ROOT, text=True, capture_output=True, check=True).stdout.splitlines()
        if len(resolved) != len(commits) or any(len(row.split()) != 2 or row.split()[1] != 'commit' for row in resolved):
            raise ValueError('An integrated revision is missing, ambiguous or not a commit')
        reachable = set(git('rev-list', 'HEAD').splitlines())
        for commit, row in zip(commits, resolved):
            if row.split()[0] not in reachable:
                raise ValueError('Worker commit is not merged into main: ' + commit)
    if not (ROOT/'runtime/Cargo.toml').is_file() or (ROOT/'runtime/.git').exists():
        raise ValueError('runtime must be a tracked subtree, not another repository')
    return git('rev-parse', 'HEAD')

if __name__ == '__main__':
    try:
        print('Integration ready on main:', check())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit('Integration blocked: ' + str(error))
