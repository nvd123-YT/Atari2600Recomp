# Release and versioning workflow

The main repository's release workflow creates separate GUI and headless CLI downloads. It is separate from the GitHub Actions build workflow generated inside each exported game project.

## Automatic releases from main

Every push to the main branch triggers .github/workflows/release.yml. The workflow:

1. Checks out the repository history and release tags.
2. Calculates a new semantic version.
3. Builds and tests the GUI and CLI packages on Linux x86_64, Apple Silicon macOS, and Windows x64.
4. Generates SHA-256 checksums for the release files.
5. Publishes a GitHub Release only after the Linux, macOS, and Windows packaging jobs all succeed.

The publish job is restricted to main. A push to another branch does not publish a release.

## How the version is calculated

Versions use MAJOR.MINOR.PATCH without the leading v in the workflow input; published tags have a leading v.

- On the first run when no vMAJOR.MINOR.PATCH tag exists, the workflow uses the version in the root CMakeLists.txt. If that cannot be read, it uses 0.2.0.
- After a release tag exists, a normal push to main defaults to a patch bump. For example, v1.2.3 becomes v1.2.4.
- A tag that already exists cannot be published again.

## Choose a minor/major bump or an exact version

To choose a bump manually:

1. Open the repository's **Actions** tab.
2. Select **Atari 2600 Recomp Build and Release**.
3. Choose **Run workflow** and select the main branch.
4. Select patch, minor, or major in the bump field.
5. Leave the version field empty and start the workflow.

The workflow calculates the next version from the latest semantic release tag. For example, a minor bump after v1.2.3 produces v1.3.0; a major bump produces v2.0.0.

To specify an exact version, enter MAJOR.MINOR.PATCH in the version field without a leading v, such as 2.0.0. The exact version must not already have a tag. When an exact version is supplied, it takes precedence over the bump selection.

## Release downloads

Each successful release includes:

| Platform | GUI package | CLI package |
|---|---|---|
| Linux x86_64 | AppImage | TAR.GZ archive |
| macOS Apple Silicon (arm64) | DMG and ZIP | ZIP archive |
| Windows x64 | ZIP archive | ZIP archive |

The release also includes SHA256SUMS.txt. The CLI packages carry the exporter templates and runtime resources required by the export-project command. No commercial ROM files are included.

## Important distinction

The release workflow packages the Atari 2600 Recomp application itself. It does not create a per-game release from a user's exported project. To turn an exported game into a native executable, follow [Building exported games](BUILDING_EXPORTED_GAMES.md).