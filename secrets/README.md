# Secrets (not committed)

This folder is for local credentials only. `.gitignore` excludes everything here
except this README, so nothing in `secrets/` can be committed by accident.

## GitHub token for `tools/github_upload.ps1`

1. Open https://github.com/settings/tokens and create a **fine-grained personal access token**.
2. Repository access: your account (so it can create the repository), or the existing repository.
3. Permissions: **Contents: Read and write**, and **Administration: Read and write** if the
   script should create the repository for you.
4. Store it in one of these places:
   - `$env:GITHUB_TOKEN` for the current shell, or
   - `secrets\github-token.txt` (one line, no quotes), or
   - `secrets\github-token.dpapi`, Windows-DPAPI-encrypted:
     ```powershell
     Read-Host -AsSecureString 'GitHub token' |
       ConvertFrom-SecureString |
       Set-Content secrets\github-token.dpapi
     ```
5. Run `.\tools\github_upload.ps1 -Repo SoarCYD` (add `-Private` for a private repo).

The DPAPI file can only be decrypted by your Windows account on this machine, which is why the
token is never shown in full, logged, or committed. Revoke the token when you are done:
https://github.com/settings/tokens

## Safer alternatives

- `gh auth login` (GitHub CLI) keeps the token in the OS credential store; the same upload can be
  done with `gh repo create` and `git push`.
- An SSH key (`ssh-keygen`, add the public key to GitHub) avoids tokens entirely.
