# Third-party software

None of these are included in the repository. `tools/get_deps.sh`
downloads the first two into `third_party/`. If you distribute a build,
include these notices with it.

## SDL2 2.30.9

https://libsdl.org/ (zlib license)

```
Copyright (C) 1997-2024 Sam Lantinga <slouken@libsdl.org>

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
```

## dr_mp3

https://github.com/mackron/dr_libs by David Reid. You may choose either
public domain (the Unlicense) or MIT-0; the full statements are at the end
of `dr_mp3.h`.

## FCEUX (development only)

https://fceux.com/ (GPL-2.0). The scripts `tools/record_trace.sh` and
`tools/fceux_*.lua` drive a separately installed FCEUX to record
verification traces. FCEUX is not part of the port and is not linked into
it.
