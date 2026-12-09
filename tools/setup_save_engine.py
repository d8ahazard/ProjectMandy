"""Fetch pinned public GPL save-engine source outside the addon repository."""
from pathlib import Path
import argparse
import os
import subprocess
from pm_runtime import save_engine

PIN = '90f54dbe63e001d80c5243e0eadd094b9c9e881d'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--destination', default=str(save_engine()))
    parser.add_argument('--repository', default=os.environ.get('PROJECT_MANDY_SAVE_ENGINE_REPOSITORY'),
                        help='Optional Story Workbench source URL at the documented revision')
    args = parser.parse_args()
    destination = Path(args.destination).resolve()
    source_root = Path(__file__).resolve().parents[1]
    if destination == source_root or source_root in destination.parents:
        raise SystemExit('Dependencies must stay outside the Project Mandy repository')
    if destination.exists():
        actual = subprocess.check_output(['git', '-C', str(destination), 'rev-parse', 'HEAD'], text=True).strip()
        if actual != PIN:
            raise SystemExit('Existing dependency differs; preserve it and choose another destination')
        print('Pinned dependency already exists:', destination)
        return
    if not args.repository:
        parser.error('Supply --repository for the optional save engine; SaveGarage import does not require it')
    destination.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['git', 'clone', '--filter=blob:none', '--no-checkout', args.repository, str(destination)], check=True)
    for command in [['sparse-checkout', 'init', '--cone'], ['sparse-checkout', 'set', 'story-workbench/engine'],
                    ['checkout', '--detach', PIN]]:
        subprocess.run(['git', '-C', str(destination), *command], check=True)
    print('External engine ready:', destination)
    print('Retain story-workbench/LICENSE, NOTICE and CREDITS.md with derived exports.')


if __name__ == '__main__':
    main()
