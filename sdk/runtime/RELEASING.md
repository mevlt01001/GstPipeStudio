# Release the runtime SDKs

The desktop release uses the top-level CMake project version and a `vX.Y.Z` tag.
The C++ SDK uses the version in `sdk/runtime/CMakeLists.txt`. The Debian package
ships that SDK under `/usr/lib/gstpipestudio/runtime`. Configure a consumer with
`-DGpsRuntimeSdk_DIR=/usr/lib/gstpipestudio/runtime/cmake` and link
`GpsRuntimeSdk::Runtime`. Bump the SDK version for changes to that interface.
The C ABI has its own compatibility number in `abi.h`.

Python uses only `sdk/runtime/python/pyproject.toml` for its package version.
A desktop or C++ change alone needs no Python tag. The desktop export kit
includes Python source without installing packages into the user's interpreter.

## One-time setup

Before pushing a release tag, configure a GitHub environment named `pypi`.
Restrict deployments to tags matching `runtime-python-v*`, require review
where available and restrict who can create these tags in repository rules.

For a new project use [PyPI pending publishers](https://pypi.org/manage/account/publishing/).
For an existing project use its Publishing settings. Select GitHub.

| Field | Value |
| --- | --- |
| PyPI project name | `gstpipestudio-runtime` |
| Owner | `mevlt01001` |
| Repository name | `GstPipeStudio` |
| Workflow name | `publish-python.yml` |
| Environment name | `pypi` |

Use only the filename in the workflow field. No stored PyPI token is needed.
A pending publisher does not reserve the name.

## Validate and publish

1. Change the Python version in a PR. Review the source archive and wheel
   under the **Python runtime** workflow. PRs and manual runs only build and
   test. They never publish.
2. After merge, run the workflow manually on main as a final dry run.
3. When ready for a public release, tag the reviewed main commit with
   `runtime-python-vX.Y.Z` using the exact version in pyproject.toml.
   Push only that tag. **Pushing a matching tag triggers live PyPI publication.**
4. Review the deployment if approvals are enabled. The publish job receives
   only the tested artifacts and requests an OIDC identity. Verify the files
   on PyPI and install the pinned release in a new environment.

Never reuse a published version. For a correction, bump the Python version
and release a new tag.
