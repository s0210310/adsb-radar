#pragma once
namespace lgfx { inline namespace v1 { class LGFX_Sprite; } }

// Full-screen messages other than the radar itself.
namespace screens {
void message(lgfx::v1::LGFX_Sprite& g, const char* title, const char* line1, const char* line2);
// A QR code with a title above and up to two lines below.
void qr(lgfx::v1::LGFX_Sprite& g, const char* title, const char* code, const char* line1,
        const char* line2);
// Text around a photo; the photo itself goes straight to the display afterwards.
// 240 x PHOTO_HEIGHT pixels from PHOTO_TOP down are left free for it.
constexpr int PHOTO_TOP = 38, PHOTO_HEIGHT = 160;
void photoFrame(lgfx::v1::LGFX_Sprite& g, const char* title, const char* credit);
// The options menu, with one line highlighted.
void menu(lgfx::v1::LGFX_Sprite& g, const char* const* lines, int count, int highlighted);
}
