# Attribution for the ENET SSH open/close

`nbt_ssh_unlock.py` opens and closes the NBT's SSH service over the ENET diagnostic port. It is a Python port of the
ENET unlock in Kammelleon's **myNBT-iD4-Apps** (the Apps Manager, `manager/src/nbt/enet/`), which is licensed
`GPL-3.0-only`. The underlying unlock method and the embedded NBT security-access key pair are the work of
**mmsa-tech** (**nbt-tool**, https://github.com/mmsa-tech/nbt-tool), also `GPL-3.0-only`; both reimplement it with
credit.

- `nbt_ssh_unlock.py` is therefore licensed `GPL-3.0-only`, not under the rest of this project's licence. Its
  `SPDX-License-Identifier` header states this.
- The seed-to-key result is verified byte-for-byte against a real ENET capture and, in the local test suite, against
  the original JavaScript via Node (`tests/installer/test_ssh_unlock.py`).

Unlocking SSH changes the head unit's configuration and is done at your own risk. The installer saves the unit's
original state to a file on the PC before opening, so that **Close SSH** can restore it.
