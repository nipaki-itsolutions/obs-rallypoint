# Third-party notices

Rallypoint – Volleyball Scoreboard for OBS is licensed under the GNU General Public
License v2.0 or later (see `LICENSE`), as required for plugins that link libobs.
It includes the following third-party components:

| Component | Version | Licence | Where |
|---|---|---|---|
| [IXWebSocket](https://github.com/machinezone/IXWebSocket) | 11.4.5 | BSD-3-Clause | `third_party/ixwebsocket/` (compiled into the plugin; TLS and zlib off) |
| [obs-websocket API header](https://github.com/obsproject/obs-websocket) | 5.3.3 | GPL-2.0-or-later | `third_party/obs-websocket/obs-websocket-api.h` |
| [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) (Project Nayuki) | 1.8.0 | MIT | `third_party/qrcodegen/` (phone-scoring QR code in the dock) |
| [doctest](https://github.com/doctest/doctest) | 2.4.11 | MIT | `third_party/doctest/` (tests only, not shipped) |
| [Barlow Condensed](https://github.com/jpt/barlow) | — | SIL Open Font License 1.1 | `data/fonts/` (licence: `OFL-BarlowCondensed.txt`) |
| [Share Tech Mono](https://fonts.google.com/specimen/Share+Tech+Mono) | — | SIL Open Font License 1.1 | `data/fonts/` (licence: `OFL-ShareTechMono.txt`) |
| [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) CMake scripts | 2023-11 | GPL-2.0 | `cmake/` |

## IXWebSocket — BSD-3-Clause

Copyright (c) 2018 Machine Zone, Inc. All rights reserved.

Redistribution and use in source and binary forms, with or without modification, are
permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of
   conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of
   conditions and the following disclaimer in the documentation and/or other materials
   provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used
   to endorse or promote products derived from this software without specific prior
   written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## QR Code generator — MIT

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of this software
and associated documentation files (the "Software"), to deal in the Software without
restriction, including without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:
- The above copyright notice and this permission notice shall be included in all copies or
  substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or implied,
  including but not limited to the warranties of merchantability, fitness for a particular
  purpose and noninfringement. In no event shall the authors or copyright holders be liable
  for any claim, damages or other liability, whether in an action of contract, tort or
  otherwise, arising from, out of or in connection with the Software or the use or other
  dealings in the Software.
