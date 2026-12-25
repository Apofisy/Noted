# Helping with Noted

Thank you for wanting to help. You don't need to write code to be useful.

## Without writing code

- **Report a problem:** use **Help > Report a problem** in Noted, or open an issue. Say what you did, what you expected and what happened.
- **Suggest an idea:** use **Help > Suggest an idea**, or the **Ideas** category in Discussions.
- **Ask a question:** use **Q&A** in Discussions.
- **Improve a translation:** the Polish one in particular is a first draft. Tell me which words sound wrong and what you would say.

Please leave private notes and passwords out of everything you post. For a security weakness, follow the [security policy](SECURITY.md) instead.

## Changing the code

1. For anything bigger than a small fix, open an issue first, so we agree on it before you spend time.
2. Follow [BUILDING.md](BUILDING.md) to build Noted and run the tests.
3. Keep each pull request to one thing, and say what you changed and how you checked it.

Some things to keep in mind:

- Noted is written in C for Windows, with no account and no syncing. Changes should keep it that way.
- Words on screen need a row in `assets/lang/translations.tsv`. English alone is fine; say so in your pull request.
- Help pages are written in `scripts/help.txt`; run `python scripts/make-help.py` to rebuild them.

By contributing, you agree that your work is shared under the same [licence](LICENSE) as Noted.
