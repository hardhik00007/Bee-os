# BEE OS virtual disk

`make run` creates `disk/bee-os-data.img` as a 16 MiB raw IDE disk when it does not already exist.
The disk image is intentionally excluded from source ZIPs and Git. It contains the BEE OS persistent filesystem data.

Do not delete this image if you want to preserve files created inside BEE OS. To start with a blank disk, stop QEMU and remove the image; the next `make run` recreates it.
