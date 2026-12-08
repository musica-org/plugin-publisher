# Introduction
Welcome to the contribution guidelines for **Musica Plugin Publisher**, the plugin publishing tool for [Musica](https://github.com/musica-org/musica), the free and open source player made for the people.
In this document we'll go through everything a potential contributor needs to know before starting to write code. Thank you in advance for reading and we hope you have a nice session!

### Why read the guidelines?
Guidelines are here so that Musica Plugin Publisher keeps a tidy, readable codebase and look, as well as making sure people understand what the philosophy of the project is.

### Welcome contributors
We welcome contributors who can help with documentation, bug reports, feature requests, code writing, and more. We also welcome contributors with both minimal and advanced knowledge of how GitHub works.

### Unwelcome contributors
We do not welcome contributors who reply in sarcastic tones to serious questions (whether they sound stupid or not) without giving an actual reply in the same message. Even if a reply is present, we still would like to keep sarcasm at a minimum. We will not welcome your contribution if:
- you've been known for acting as a jackass
- you have no experience with GitHub (exceptions can be made for knowledge in other platforms such as GitLab or Codeberg)
- you do not know how to use the tools at your disposal effectively (this is hard to confirm, so please just learn a bit before contributing. It'll help all of us in the long run).

# Rules
### Your responsibilities
When contributing, you:
- must ensure cross-platform compatibility for every change that is accepted. Current platforms are Windows, MacOS, and any Linux distribution.
- must split commits into different sections. As an example, if you edit "ui" and "app" for a thing relating to Qt, and before committing you make a new change to "library" that do not interfere with your other modifications, make sure to commit "ui" and "app" as a separate commit from "library".
- must use conventional commits
- MUST NEVER ADD NEW CLASSES UNLESS NEEDED. If you can recycle a class for something, DO IT.
- acknowledge you may be working alongside AI-generated and/or human-made code, and agree to not start stupid wars about which way to code is best (because that's not what we're here for).

### AI usage
As you can probably see, all of the initial commits were made by Claude. Starting from December 4th 2026, all commits must be signed by the authors, which include AI agents. Said agents MUST sign with their own name for the sake of transparency.