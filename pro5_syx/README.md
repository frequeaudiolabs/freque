# pro5_syx

Put Prophet-5 / Prophet-10 (Rev 4) program dumps here (`*.syx`: one program or a whole bank). The build
(`tools/gen_pro5_bank.py`) reads them in name order and PRO5 lists them after its own nine sounds.

- groups.txt picks the groups of the dumps that are kept (see it); no groups.txt: the first 40 sounds. A sound that
  repeats another byte for byte is left out.
- At most 40 sounds are kept (one bank); "max: 80" in groups.txt keeps more. `PRO5_MAX=80 ./build.sh` keeps more (240 at most); each takes about
  190 bytes of the image.
- Names come from the dump: upper case, 12 letters at most; a repeat gets a number.
- Only dumps with Sequential's wire format (ID 0x31 / 0x32, command 2 or 3) are read; others are skipped and listed
  in the build log.
- Rev 4 files are Sequential's free factory banks (sequential.com/support/download/prophet-5-10-sounds/). A file of the
  1978-84 instrument (it starts F0 01 01, 40 programs of 53 bytes) is another format and is not read: the build log says so.
- `FREQUE_pro5_sounds.syx` holds FREQUE's own 24 sounds, made from the engine's parameters by `tools/make_own_patches.py`
  (a first pass, by ear of the numbers: meant to be replaced by sounds made on the unit). Sequential's factory files are
  somebody's sounds: keep them out of a public repository.

(日本語)ここにProphet-5/10のプログラムダンプ(.syx)を入れると、ビルド時にPRO5の音色として埋め込まれます。
Sequential社のファイルは、公開リポジトリに置かないでください。
