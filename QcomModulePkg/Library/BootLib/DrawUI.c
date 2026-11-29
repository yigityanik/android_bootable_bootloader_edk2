/* Copyright (c) 2016-2019, The Linux Foundation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *   * Redistributions of source code must retain the above copyright
 *     notice, this list of conditions and the following disclaimer.
 *   * Redistributions in binary form must reproduce the above
 *     copyright notice, this list of conditions and the following
 *     disclaimer in the documentation and/or other materials provided
 *     with the distribution.
 *   * Neither the name of The Linux Foundation, Inc. nor the names of its
 *     contributors may be used to endorse or promote products derived
 *     from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
 * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
 * IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DrawUI.h>
#include <Library/Fonts.h>
#include <Library/FastbootFontData.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UpdateDeviceTree.h>
#include <Protocol/GraphicsOutput.h>
#include <Uefi.h>
#include <Protocol/HiiFont.h>

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL *GraphicsOutputProtocol;
STATIC EFI_GRAPHICS_OUTPUT_BLT_PIXEL *LogoBlt;
STATIC EFI_HII_FONT_PROTOCOL  *gHiiFont = NULL;

STATIC CHAR16 *mFactorName[] = {
        [1] = (CHAR16 *)L"",        [2] = (CHAR16 *)SYSFONT_2x,
        [3] = (CHAR16 *)SYSFONT_3x, [4] = (CHAR16 *)SYSFONT_4x,
        [5] = (CHAR16 *)SYSFONT_5x, [6] = (CHAR16 *)SYSFONT_6x,
        [7] = (CHAR16 *)SYSFONT_7x, [8] = (CHAR16 *)SYSFONT_8x,
};

STATIC EFI_GRAPHICS_OUTPUT_BLT_PIXEL mColors[] = {
        [BGR_WHITE] = {0xff, 0xff, 0xff, 0x00},
        [BGR_BLACK] = {0x00, 0x00, 0x00, 0x00},
        [BGR_ORANGE] = {0x00, 0xa5, 0xff, 0x00},
        [BGR_YELLOW] = {0x00, 0xff, 0xff, 0x00},
        [BGR_RED] = {0x00, 0x00, 0x98, 0x00},
        [BGR_GREEN] = {0x00, 0xff, 0x00, 0x00},
        [BGR_BLUE] = {0xff, 0x00, 0x00, 0x00},
        [BGR_CYAN] = {0xff, 0xff, 0x00, 0x00},
        [BGR_SILVER] = {0xc0, 0xc0, 0xc0, 0x00},
  {0xA3, 0x4F, 0xFF, 0x00}, /* Fastboot pink */
  {0x30, 0x30, 0x30, 0x00}, /* Fastboot dark gray */
};

STATIC UINT32 GetResolutionWidth (VOID)
{
  STATIC UINT32 Width;
  EFI_HANDLE ConsoleHandle = (EFI_HANDLE)NULL;

  /* Get the width from the protocal at the first time */
  if (Width)
    return Width;

  if (GraphicsOutputProtocol == NULL) {
    ConsoleHandle = gST->ConsoleOutHandle;
    if (ConsoleHandle == NULL) {
      DEBUG (
          (EFI_D_ERROR,
           "Failed to get the handle for the active console input device.\n"));
      return 0;
    }

    gBS->HandleProtocol (ConsoleHandle, &gEfiGraphicsOutputProtocolGuid,
                         (VOID **)&GraphicsOutputProtocol);
    if (GraphicsOutputProtocol == NULL) {
      DEBUG ((EFI_D_ERROR, "Failed to get the graphics output protocol.\n"));
      return 0;
    }
  }
  Width = GraphicsOutputProtocol->Mode->Info->HorizontalResolution;
  if (!Width)
    DEBUG ((EFI_D_ERROR, "Failed to get the width of the screen.\n"));

  return Width;
}

STATIC UINT32 GetResolutionHeight (VOID)
{
  STATIC UINT32 Height;
  EFI_HANDLE ConsoleHandle = (EFI_HANDLE)NULL;

  /* Get the height from the protocal at the first time */
  if (Height)
    return Height;

  if (GraphicsOutputProtocol == NULL) {
    ConsoleHandle = gST->ConsoleOutHandle;
    if (ConsoleHandle == NULL) {
      DEBUG (
          (EFI_D_ERROR,
           "Failed to get the handle for the active console input device.\n"));
      return 0;
    }

    gBS->HandleProtocol (ConsoleHandle, &gEfiGraphicsOutputProtocolGuid,
                         (VOID **)&GraphicsOutputProtocol);
    if (GraphicsOutputProtocol == NULL) {
      DEBUG ((EFI_D_ERROR, "Failed to get the graphics output protocol.\n"));
      return 0;
    }
  }
  Height = GraphicsOutputProtocol->Mode->Info->VerticalResolution;
  if (!Height)
    DEBUG ((EFI_D_ERROR, "Failed to get the height of the screen.\n"));

  return Height;
}


UINT32
GetScreenWidth (VOID)
{
  return GetResolutionWidth ();
}

UINT32
GetScreenHeight (VOID)
{
  return GetResolutionHeight ();
}



STATIC CONST FASTBOOT_FONT *
GetFastbootFont (UINT32 Size)
{
  return Size == FASTBOOT_TEXT_SMALL ? &gFastbootFontSmall : &gFastbootFontLarge;
}

STATIC CONST FASTBOOT_GLYPH *
GetFastbootGlyph (CONST FASTBOOT_FONT *Font, UINT8 Ch)
{
  if (Ch < FASTBOOT_FONT_FIRST || Ch > FASTBOOT_FONT_LAST)
    Ch = '?';

  return &Font->Glyphs[Ch - FASTBOOT_FONT_FIRST];
}

STATIC EFI_GRAPHICS_OUTPUT_BLT_PIXEL
RgbToBltPixel (UINT32 Rgb)
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Pixel;

  Pixel.Blue = (UINT8)(Rgb & 0xFF);
  Pixel.Green = (UINT8)((Rgb >> 8) & 0xFF);
  Pixel.Red = (UINT8)((Rgb >> 16) & 0xFF);
  Pixel.Reserved = 0;

  return Pixel;
}

STATIC VOID
BlendPixel (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Dst,
            EFI_GRAPHICS_OUTPUT_BLT_PIXEL Src,
            UINT32 Alpha)
{
  Dst->Blue = (UINT8)((Src.Blue * Alpha + Dst->Blue * (255 - Alpha)) / 255);
  Dst->Green = (UINT8)((Src.Green * Alpha + Dst->Green * (255 - Alpha)) / 255);
  Dst->Red = (UINT8)((Src.Red * Alpha + Dst->Red * (255 - Alpha)) / 255);
}

STATIC EFI_STATUS
BltToScreen (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Buffer,
             UINT32 X,
             UINT32 Y,
             UINT32 Width,
             UINT32 Height)
{
  UINT32 ScreenWidth = GetResolutionWidth ();
  UINT32 ScreenHeight = GetResolutionHeight ();
  UINT32 DrawWidth = Width;
  UINT32 DrawHeight = Height;

  if (GraphicsOutputProtocol == NULL)
    return EFI_NOT_READY;

  if (X >= ScreenWidth || Y >= ScreenHeight)
    return EFI_INVALID_PARAMETER;

  if (DrawWidth > ScreenWidth - X)
    DrawWidth = ScreenWidth - X;

  if (DrawHeight > ScreenHeight - Y)
    DrawHeight = ScreenHeight - Y;

  return GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol,
      Buffer,
      EfiBltBufferToVideo,
      0,
      0,
      X,
      Y,
      DrawWidth,
      DrawHeight,
      Width * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
}

UINT32
GetFastbootTextWidth (CONST CHAR8 *Text, UINT32 Size)
{
  CONST FASTBOOT_FONT *Font = GetFastbootFont (Size);
  UINT32 Width = 0;
  UINTN i;

  if (Text == NULL)
    return 0;

  for (i = 0; Text[i] != '\0'; i++)
    Width += GetFastbootGlyph (Font, (UINT8)Text[i])->Advance;

  return Width;
}

UINT32
GetFastbootTextHeight (UINT32 Size)
{
  return GetFastbootFont (Size)->Height;
}

UINT32
GetFastbootTextAscent (UINT32 Size)
{
  return GetFastbootFont (Size)->Ascent;
}

UINT32
GetFastbootLineHeight (UINT32 Size)
{
  return GetFastbootFont (Size)->LineHeight;
}

EFI_STATUS
DrawFastbootText (CONST CHAR8 *Text,
                  UINT32 Size,
                  UINT32 X,
                  UINT32 Baseline,
                  UINT32 Rgb)
{
  CONST FASTBOOT_FONT *Font = GetFastbootFont (Size);
  CONST FASTBOOT_GLYPH *Glyph;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Buffer;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Color;
  EFI_STATUS Status;
  UINT32 Width;
  UINT32 CursorX = 0;
  UINT32 Row;
  UINT32 Col;
  INT32 PixelX;
  UINTN i;

  if (Text == NULL || Baseline < Font->Ascent)
    return EFI_INVALID_PARAMETER;

  Width = GetFastbootTextWidth (Text, Size);
  if (Width == 0)
    return EFI_SUCCESS;

  Buffer = AllocateZeroPool (
      (UINTN)Width * Font->Height * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (Buffer == NULL)
    return EFI_OUT_OF_RESOURCES;

  Color = RgbToBltPixel (Rgb);

  for (i = 0; Text[i] != '\0'; i++) {
    Glyph = GetFastbootGlyph (Font, (UINT8)Text[i]);

    for (Row = 0; Row < Glyph->Rows; Row++) {
      for (Col = 0; Col < Glyph->Width; Col++) {
        UINT32 Index = Glyph->Offset + Row * Glyph->Width + Col;
        UINT32 Alpha = ((Font->Alpha[Index >> 1] >> ((Index & 1) * 4)) & 0xF) * 17;

        PixelX = (INT32)CursorX + Glyph->BearingX + (INT32)Col;
        if (Alpha == 0 || PixelX < 0 || PixelX >= (INT32)Width)
          continue;

        BlendPixel (
            &Buffer[(Glyph->Top + Row) * Width + PixelX], Color, Alpha);
      }
    }

    CursorX += Glyph->Advance;
  }

  Status = BltToScreen (Buffer, X, Baseline - Font->Ascent, Width,
                        Font->Height);
  FreePool (Buffer);

  return Status;
}

/* Shape coordinates are in quarter pixels and sampled on a 4x4 grid. */
#define SUBPIXEL_SHIFT 2
#define SUBPIXEL_COUNT (1 << SUBPIXEL_SHIFT)

STATIC BOOLEAN
IsNearSegment (INT64 Px, INT64 Py,
               INT64 Ax, INT64 Ay,
               INT64 Bx, INT64 By,
               INT64 HalfWidth)
{
  INT64 Dx = Bx - Ax;
  INT64 Dy = By - Ay;
  INT64 LenSq = Dx * Dx + Dy * Dy;
  INT64 T = (Px - Ax) * Dx + (Py - Ay) * Dy;
  INT64 Cx;
  INT64 Cy;

  if (T <= 0) {
    Cx = Ax;
    Cy = Ay;
  } else if (T >= LenSq) {
    Cx = Bx;
    Cy = By;
  } else {
    Cx = Ax + (Dx * T) / LenSq;
    Cy = Ay + (Dy * T) / LenSq;
  }

  return (Px - Cx) * (Px - Cx) + (Py - Cy) * (Py - Cy) <=
         HalfWidth * HalfWidth;
}

STATIC VOID
PaintChevron (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Buffer,
              UINT32 Width,
              UINT32 Height,
              CONST INT32 *Points,
              INT32 HalfWidth,
              EFI_GRAPHICS_OUTPUT_BLT_PIXEL Color)
{
  UINT32 X;
  UINT32 Y;
  UINT32 Sx;
  UINT32 Sy;
  UINT32 Hits;

  for (Y = 0; Y < Height; Y++) {
    for (X = 0; X < Width; X++) {
      Hits = 0;

      for (Sy = 0; Sy < SUBPIXEL_COUNT; Sy++) {
        for (Sx = 0; Sx < SUBPIXEL_COUNT; Sx++) {
          INT64 Px = ((INT64)X << SUBPIXEL_SHIFT) + Sx;
          INT64 Py = ((INT64)Y << SUBPIXEL_SHIFT) + Sy;

          if (IsNearSegment (Px, Py, Points[0], Points[1], Points[2],
                             Points[3], HalfWidth) ||
              IsNearSegment (Px, Py, Points[2], Points[3], Points[4],
                             Points[5], HalfWidth))
            Hits++;
        }
      }

      if (Hits != 0)
        BlendPixel (&Buffer[Y * Width + X], Color,
                    Hits * 255 / (SUBPIXEL_COUNT * SUBPIXEL_COUNT));
    }
  }
}

STATIC INT64
EdgeFunction (INT64 Ax, INT64 Ay, INT64 Bx, INT64 By, INT64 Px, INT64 Py)
{
  return (Bx - Ax) * (Py - Ay) - (By - Ay) * (Px - Ax);
}

EFI_STATUS
DrawFastbootWarningIcon (UINT32 X, UINT32 Y, UINT32 Rgb)
{
  STATIC CONST INT32 Triangle[] = {238, 39, 460, 417, 18, 417};
  STATIC CONST INT32 Holes[][4] = {{222, 198, 258, 276}, {222, 318, 258, 360}};
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Buffer;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Color = RgbToBltPixel (Rgb);
  UINT32 Size = FASTBOOT_WARNING_ICON_SIZE;
  UINT32 Px;
  UINT32 Py;
  UINT32 Sx;
  UINT32 Sy;
  UINT32 Hits;
  UINTN i;
  EFI_STATUS Status;

  Buffer = AllocateZeroPool (
      (UINTN)Size * Size * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (Buffer == NULL)
    return EFI_OUT_OF_RESOURCES;

  for (Py = 0; Py < Size; Py++) {
    for (Px = 0; Px < Size; Px++) {
      Hits = 0;

      for (Sy = 0; Sy < SUBPIXEL_COUNT; Sy++) {
        for (Sx = 0; Sx < SUBPIXEL_COUNT; Sx++) {
          INT64 Qx = ((INT64)Px << SUBPIXEL_SHIFT) + Sx;
          INT64 Qy = ((INT64)Py << SUBPIXEL_SHIFT) + Sy;
          BOOLEAN Inside;

          Inside =
              EdgeFunction (Triangle[0], Triangle[1], Triangle[2], Triangle[3],
                            Qx, Qy) >= 0 &&
              EdgeFunction (Triangle[2], Triangle[3], Triangle[4], Triangle[5],
                            Qx, Qy) >= 0 &&
              EdgeFunction (Triangle[4], Triangle[5], Triangle[0], Triangle[1],
                            Qx, Qy) >= 0;

          for (i = 0; Inside && i < ARRAY_SIZE (Holes); i++) {
            if (Qx >= Holes[i][0] && Qx < Holes[i][2] &&
                Qy >= Holes[i][1] && Qy < Holes[i][3])
              Inside = FALSE;
          }

          if (Inside)
            Hits++;
        }
      }

      if (Hits != 0)
        BlendPixel (&Buffer[Py * Size + Px], Color,
                    Hits * 255 / (SUBPIXEL_COUNT * SUBPIXEL_COUNT));
    }
  }

  Status = BltToScreen (Buffer, X, Y, Size, Size);
  FreePool (Buffer);

  return Status;
}

EFI_STATUS
DrawFastbootPowerTab (UINT32 X, UINT32 Y, BOOLEAN FacingRight)
{
  STATIC CONST INT32 Chevron[] = {118, 300, 171, 360, 118, 420};
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Buffer;
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL White = RgbToBltPixel (0xFFFFFF);
  INT32 Points[6];
  UINT32 Width = FASTBOOT_POWER_TAB_WIDTH;
  UINT32 Height = FASTBOOT_POWER_TAB_HEIGHT;
  UINT32 Radius = FASTBOOT_POWER_TAB_RADIUS;
  UINT32 Row;
  UINT32 Col;
  UINT32 Inset;
  EFI_STATUS Status;
  UINTN i;

  Buffer = AllocateZeroPool (
      (UINTN)Width * Height * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (Buffer == NULL)
    return EFI_OUT_OF_RESOURCES;

  for (Row = 0; Row < Height; Row++) {
    Inset = 0;
    if (Row < Radius)
      Inset = Radius - Row;
    else if (Row >= Height - Radius)
      Inset = Row - (Height - Radius) + 1;

    for (Col = Inset; Col < Width; Col++)
      Buffer[Row * Width + (FacingRight ? Col : Width - 1 - Col)] = White;
  }

  for (i = 0; i < ARRAY_SIZE (Points); i++) {
    Points[i] = Chevron[i];
    if (!FacingRight && (i % 2) == 0)
      Points[i] = (INT32)(Width << SUBPIXEL_SHIFT) - Chevron[i];
  }

  PaintChevron (Buffer, Width, Height, Points, 11, RgbToBltPixel (0x1F1F1F));

  Status = BltToScreen (Buffer, X, Y, Width, Height);
  FreePool (Buffer);

  return Status;
}

EFI_STATUS
DrawFastbootVolumeArrow (UINT32 X, UINT32 Y, BOOLEAN Up)
{
  STATIC CONST INT32 ArrowUp[] = {81, 168, 142, 106, 204, 168};
  STATIC CONST INT32 ArrowDown[] = {81, 120, 142, 182, 204, 120};
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Buffer;
  UINT32 Size = FASTBOOT_VOLUME_ARROW_SIZE;
  EFI_STATUS Status;

  Buffer = AllocateZeroPool (
      (UINTN)Size * Size * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (Buffer == NULL)
    return EFI_OUT_OF_RESOURCES;

  PaintChevron (Buffer, Size, Size, Up ? ArrowUp : ArrowDown, 13,
                RgbToBltPixel (0xA3A3A3));

  Status = BltToScreen (Buffer, X, Y, Size, Size);
  FreePool (Buffer);

  return Status;
}


STATIC UINT32
GetPowerKeyY (VOID)
{
  return GetResolutionHeight () * 230 / 1000;
}

VOID
DrawFastbootKeyGuides (BOOLEAN WithVolumeKeys)
{
  UINT32 Height = GetResolutionHeight ();

  if (WithVolumeKeys) {
    DrawFastbootVolumeArrow (0,
                             Height * 245 / 1000 -
                                 FASTBOOT_VOLUME_ARROW_SIZE / 2,
                             TRUE);
    DrawFastbootVolumeArrow (0,
                             Height * 315 / 1000 -
                                 FASTBOOT_VOLUME_ARROW_SIZE / 2,
                             FALSE);
  }

  DrawFastbootPowerTab (GetResolutionWidth () - FASTBOOT_POWER_TAB_WIDTH,
                        GetPowerKeyY () - FASTBOOT_POWER_TAB_HEIGHT / 2, TRUE);
}

VOID
DrawFastbootVolumeHint (VOID)
{
  UINT32 Baseline = FASTBOOT_HINT_BASELINE;

  DrawFastbootText ("Press Volume keys to", FASTBOOT_TEXT_SMALL,
                    FASTBOOT_HINT_X, Baseline, FASTBOOT_COLOR_GRAY);
  Baseline += GetFastbootLineHeight (FASTBOOT_TEXT_SMALL);
  DrawFastbootText ("select different menu", FASTBOOT_TEXT_SMALL,
                    FASTBOOT_HINT_X, Baseline, FASTBOOT_COLOR_GRAY);
}

EFI_STATUS
DrawFastbootSelection (CONST CHAR8 *Text, UINT32 ClearWidth)
{
  UINT32 RightX = GetResolutionWidth () - FASTBOOT_SELECTION_MARGIN;
  UINT32 Baseline = GetPowerKeyY () + FASTBOOT_SELECTION_CAP_OFFSET;
  UINT32 Width = GetFastbootTextWidth (Text, FASTBOOT_TEXT_LARGE);

  if (ClearWidth < Width)
    ClearWidth = Width;
  if (ClearWidth > RightX)
    ClearWidth = RightX;

  FillRect (RightX - ClearWidth,
            Baseline - GetFastbootTextAscent (FASTBOOT_TEXT_LARGE),
            ClearWidth, GetFastbootTextHeight (FASTBOOT_TEXT_LARGE),
            BGR_BLACK);

  return DrawFastbootText (Text, FASTBOOT_TEXT_LARGE, RightX - Width, Baseline,
                           FASTBOOT_COLOR_WHITE);
}

UINT32
DrawFastbootParagraph (CONST CHAR8 *Text,
                       UINT32 Size,
                       UINT32 Baseline,
                       UINT32 Rgb)
{
  CHAR8 Line[MAX_MSG_SIZE];
  UINT32 MaxWidth = GetResolutionWidth () - 2 * FASTBOOT_TEXT_X;
  UINT32 LineHeight = GetFastbootLineHeight (Size);
  UINTN LineLen = 0;
  UINTN WordStart;
  UINTN WordLen;
  UINTN i = 0;

  if (Text == NULL)
    return Baseline;

  while (TRUE) {
    if (Text[i] == '\0' || Text[i] == '\n') {
      Line[LineLen] = '\0';
      if (LineLen != 0)
        DrawFastbootText (Line, Size, FASTBOOT_TEXT_X, Baseline, Rgb);
      if (Text[i] == '\0')
        return Baseline + (LineLen != 0 ? LineHeight : 0);
      Baseline += LineHeight;
      LineLen = 0;
      i++;
      continue;
    }

    if (Text[i] == ' ') {
      i++;
      continue;
    }

    WordStart = i;
    while (Text[i] != '\0' && Text[i] != '\n' && Text[i] != ' ')
      i++;
    WordLen = i - WordStart;

    if (LineLen != 0) {
      if (LineLen + 1 + WordLen < sizeof (Line)) {
        Line[LineLen] = ' ';
        CopyMem (&Line[LineLen + 1], &Text[WordStart], WordLen);
        Line[LineLen + 1 + WordLen] = '\0';
        if (GetFastbootTextWidth (Line, Size) <= MaxWidth) {
          LineLen += 1 + WordLen;
          continue;
        }
      }
      Line[LineLen] = '\0';
      DrawFastbootText (Line, Size, FASTBOOT_TEXT_X, Baseline, Rgb);
      Baseline += LineHeight;
      LineLen = 0;
    }

    if (WordLen >= sizeof (Line))
      WordLen = sizeof (Line) - 1;
    CopyMem (Line, &Text[WordStart], WordLen);
    LineLen = WordLen;
  }
}

EFI_STATUS
FillRect (UINT32 X,
          UINT32 Y,
          UINT32 Width,
          UINT32 Height,
          UINT32 Color)
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Pixel;
  UINT32 ScreenWidth;
  UINT32 ScreenHeight;

  ScreenWidth = GetResolutionWidth ();
  ScreenHeight = GetResolutionHeight ();

  if (!ScreenWidth || !ScreenHeight)
    return EFI_UNSUPPORTED;

  if (Color >= ARRAY_SIZE (mColors))
    return EFI_INVALID_PARAMETER;

  if (X >= ScreenWidth || Y >= ScreenHeight)
    return EFI_INVALID_PARAMETER;

  if (Width > ScreenWidth - X)
    Width = ScreenWidth - X;

  if (Height > ScreenHeight - Y)
    Height = ScreenHeight - Y;

  Pixel = mColors[Color];

  return GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol,
      &Pixel,
      EfiBltVideoFill,
      0,
      0,
      X,
      Y,
      Width,
      Height,
      0);
}

EFI_STATUS BackUpBootLogoBltBuffer (VOID)
{
  EFI_STATUS Status;
  UINT32 Width;
  UINT32 Height;
  UINT64 BufferSize;

  /* Return directly if it's already backed up the boot logo blt buffer */
  if (LogoBlt)
    return EFI_SUCCESS;

  Width = GetResolutionWidth ();
  Height = GetResolutionHeight ();
  if (!Width || !Height) {
    DEBUG ((EFI_D_ERROR, "Failed to get width or height\n"));
    return EFI_UNSUPPORTED;
  }

  /* Ensure the Height * Width doesn't overflow */
  if (Height > DivU64x64Remainder ((UINTN)~0, Width, NULL)) {
    DEBUG ((EFI_D_ERROR, "Height * Width overflow\n"));
    return EFI_UNSUPPORTED;
  }
  BufferSize = MultU64x64 (Width, Height);

  /* Ensure the BufferSize * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL) doesn't
   * overflow */
  if (BufferSize >
      DivU64x32 ((UINTN)~0, sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL))) {
    DEBUG ((EFI_D_ERROR,
            "BufferSize * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL) overflow\n"));
    return EFI_UNSUPPORTED;
  }

  LogoBlt = AllocateZeroPool ((UINTN)BufferSize *
                              sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
  if (LogoBlt == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol, LogoBlt, EfiBltVideoToBltBuffer, 0, 0, 0, 0,
      Width, Height, Width * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));

  if (Status != EFI_SUCCESS) {
    FreePool (LogoBlt);
    LogoBlt = NULL;
  }

  return Status;
}

// This function would restore the boot logo if the display on the screen is
// changed.
VOID RestoreBootLogoBitBuffer (VOID)
{
  EFI_STATUS Status;
  UINT32 Width;
  UINT32 Height;

  /* Return directly if the boot logo bit buffer is null */
  if (!LogoBlt) {
    return;
  }

  Width = GetResolutionWidth ();
  Height = GetResolutionHeight ();
  if (!Width || !Height) {
    DEBUG ((EFI_D_ERROR, "Failed to get width or height\n"));
    return;
  }

  /* Ensure the Height * Width doesn't overflow */
  if (Height > DivU64x64Remainder ((UINTN)~0, Width, NULL)) {
    DEBUG ((EFI_D_ERROR, "Height * Width overflow\n"));
    return;
  }

  Status = GraphicsOutputProtocol->Blt (
      GraphicsOutputProtocol, LogoBlt, EfiBltBufferToVideo, 0, 0, 0, 0, Width,
      Height, Width * sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));

  if (Status != EFI_SUCCESS) {
    FreePool (LogoBlt);
    LogoBlt = NULL;
  }
}

VOID FreeBootLogoBltBuffer (VOID)
{
  if (LogoBlt) {
    FreePool (LogoBlt);
    LogoBlt = NULL;
  }
}

STATIC UINT32 GetDisplayMode  (VOID)
{
  if (GetResolutionWidth () < GetResolutionHeight ()) {
    return PORTRAIT_MODE;
  }

  return HORIZONTAL_MODE;
}

/* Get max row */
STATIC UINT32 GetMaxRow (VOID)
{
  EFI_STATUS Status;
  UINT32 FontBaseHeight = EFI_GLYPH_HEIGHT;
  UINT32 MaxRow = 0;
  EFI_IMAGE_OUTPUT *Blt = NULL;

  Status = gBS->LocateProtocol (&gEfiHiiFontProtocolGuid, NULL,
                               (VOID **) &gHiiFont);
  if (EFI_ERROR (Status)) {
    return MaxRow;
  }

  Status = gHiiFont->GetGlyph (gHiiFont, 'a', NULL, &Blt, NULL);
  if (!EFI_ERROR (Status)) {
    if (Blt) {
      FontBaseHeight = Blt->Height;
    }
  }
  MaxRow = GetResolutionHeight() / FontBaseHeight;
  return MaxRow;
}

/* Get Max font count per row */
STATIC UINT32 GetMaxFontCount (VOID)
{
  EFI_STATUS Status;
  UINT32 FontBaseWidth = EFI_GLYPH_WIDTH;
  UINT32 max_count = 0;
  EFI_IMAGE_OUTPUT *Blt = NULL;

  Status = gBS->LocateProtocol (&gEfiHiiFontProtocolGuid, NULL,
                               (VOID **) &gHiiFont);
  if (EFI_ERROR (Status)) {
    return max_count;
  }

  Status = gHiiFont->GetGlyph (gHiiFont, 'a', NULL, &Blt, NULL);
  if (!EFI_ERROR (Status)) {
    if (Blt)
      FontBaseWidth = Blt->Width;
  }
  max_count = GetResolutionWidth () / FontBaseWidth;
  return max_count;
}

/**
  Get Font's scale factor
  @param[in] ScaleFactorType The type of the scale factor.
  @retval    ScaleFactor     Get the suitable scale factor base on the
                             scale factor's type.
 **/
STATIC UINT32
GetFontScaleFactor (UINT32 ScaleFactorType)
{
  UINT32 NumPerRow = 0;
  UINT32 ScaleFactor = 0;
  UINT32 ScaleFactor1 = 0;
  UINT32 ScaleFactor2 = 0;
  UINT32 MaxRow = 0;

  NumPerRow = CHAR_NUM_PERROW_POR;
  MaxRow = MAX_ROW_FOR_POR;
  if (GetDisplayMode () ==  HORIZONTAL_MODE) {
    NumPerRow = CHAR_NUM_PERROW_HOR;
    MaxRow = MAX_ROW_FOR_HOR;
  }
  ScaleFactor1 = GetMaxFontCount () / NumPerRow;
  ScaleFactor2 = GetMaxRow () / MaxRow;

  ScaleFactor = ScaleFactor1 > ScaleFactor2 ? ScaleFactor2 : ScaleFactor1;
  if (ScaleFactor < 2) {
    ScaleFactor = 1;
  } else if (ScaleFactor > ((ARRAY_SIZE (mFactorName) - 1) / MAX_FACTORTYPE)) {
    ScaleFactor = (ARRAY_SIZE (mFactorName) - 1) / MAX_FACTORTYPE;
  }

  return ScaleFactor * ScaleFactorType;
}

/* Get factor name base on the scale factor type */
STATIC CHAR16 *
GetFontFactorName (UINT32 ScaleFactorType)
{
  UINT32 ScaleFactor = GetFontScaleFactor (ScaleFactorType);

  if (ScaleFactor <= (ARRAY_SIZE (mFactorName) - 1)) {
    return mFactorName[ScaleFactor];
  } else {
    return (CHAR16 *)SYSFONT_3x;
  }
}

STATIC VOID
SetBltBuffer (EFI_IMAGE_OUTPUT *BltBuffer)
{
  BltBuffer->Width = (UINT16)GetResolutionWidth ();
  BltBuffer->Height = (UINT16)GetResolutionHeight ();
  BltBuffer->Image.Screen = GraphicsOutputProtocol;
}

STATIC VOID
SetDisplayInfo (MENU_MSG_INFO *TargetMenu,
                EFI_FONT_DISPLAY_INFO *FontDisplayInfo)
{
  /* Foreground */
  FontDisplayInfo->ForegroundColor.Blue = mColors[TargetMenu->FgColor].Blue;
  FontDisplayInfo->ForegroundColor.Green = mColors[TargetMenu->FgColor].Green;
  FontDisplayInfo->ForegroundColor.Red = mColors[TargetMenu->FgColor].Red;
  /* Background */
  FontDisplayInfo->BackgroundColor.Blue = mColors[TargetMenu->BgColor].Blue;
  FontDisplayInfo->BackgroundColor.Green = mColors[TargetMenu->BgColor].Green;
  FontDisplayInfo->BackgroundColor.Red = mColors[TargetMenu->BgColor].Red;

  /* Set font name */
  FontDisplayInfo->FontInfoMask =
      EFI_FONT_INFO_ANY_SIZE | EFI_FONT_INFO_ANY_STYLE;
  gBS->CopyMem (&FontDisplayInfo->FontInfo.FontName,
                GetFontFactorName (TargetMenu->ScaleFactorType),
                StrSize (GetFontFactorName (TargetMenu->ScaleFactorType)));
}

STATIC VOID
StrAlignRight (CHAR8 *Msg, CHAR8 *FilledChar, UINT32 ScaleFactorType)
{
  UINT32 i = 0;
  UINT32 diff = 0;
  CHAR8 *StrSourceTemp = NULL;
  UINT32 Max_x = GetMaxFontCount ();
  UINT32 factor = GetFontScaleFactor (ScaleFactorType);

  if (Max_x / factor > AsciiStrLen (Msg)) {
    diff = Max_x / factor - AsciiStrLen (Msg);
    StrSourceTemp = AllocateZeroPool (MAX_MSG_SIZE);
    if (StrSourceTemp == NULL) {
      DEBUG ((EFI_D_ERROR,
             "Failed to allocate zero pool for StrSourceTemp.\n"));
      return;
    }

    for (i = 0; i < diff; i++) {
      AsciiStrnCatS (StrSourceTemp, MAX_MSG_SIZE, FilledChar, 1);
    }
    AsciiStrnCatS (StrSourceTemp, MAX_MSG_SIZE, Msg, Max_x / factor);
    gBS->CopyMem (Msg, StrSourceTemp, AsciiStrSize (StrSourceTemp));
    FreePool (StrSourceTemp);
  }
}

STATIC VOID
StrAlignLeft (CHAR8 *Msg,
              UINT32 MaxMsgSize,
              CHAR8 *FilledChar,
              UINT32 ScaleFactorType)
{
  UINT32 i = 0;
  UINT32 diff = 0;
  CHAR8 *StrSourceTemp = NULL;
  UINT32 Max_x = GetMaxFontCount ();
  UINT32 factor = GetFontScaleFactor (ScaleFactorType);

  if (Max_x / factor > AsciiStrLen (Msg)) {
    diff = Max_x / factor - AsciiStrLen (Msg);
    StrSourceTemp = AllocateZeroPool (MAX_MSG_SIZE);
    if (StrSourceTemp == NULL) {
      DEBUG ((EFI_D_ERROR,
             "Failed to allocate zero pool for StrSourceTemp.\n"));
      return;
    }

    for (i = 0; i < diff; i++) {
      AsciiStrnCatS (StrSourceTemp, MAX_MSG_SIZE, FilledChar, 1);
    }
    AsciiStrnCatS (Msg, MaxMsgSize,
                   StrSourceTemp, AsciiStrLen (StrSourceTemp));
    FreePool (StrSourceTemp);
  }
}

/* Message string manipulation base on the attribute of the message
 * LINEATION:   Fill a string with "_", for drawing a line
 * ALIGN_RIGHT: String align right and fill this string with " "
 * ALIGN_LEFT:  String align left and fill this string with " "
 * OPTION_ITEM: String align left and fill this string with " ",
 *              for updating the whole line's background
 */
STATIC VOID
ManipulateMenuMsg (MENU_MSG_INFO *TargetMenu)
{
  switch (TargetMenu->Attribute) {
  case LINEATION:
    StrAlignLeft (TargetMenu->Msg, sizeof (TargetMenu->Msg), "_",
                  TargetMenu->ScaleFactorType);
    break;
  case ALIGN_RIGHT:
    StrAlignRight (TargetMenu->Msg, " ", TargetMenu->ScaleFactorType);
    break;
  case ALIGN_LEFT:
  case OPTION_ITEM:
    StrAlignLeft (TargetMenu->Msg, sizeof (TargetMenu->Msg), " ",
                  TargetMenu->ScaleFactorType);
    break;
  }
}

/**
  Draw menu on the screen
  @param[in] TargetMenu    The message info.
  @param[in, out] pHeight  The Pointer for increased height.
  @retval EFI_SUCCESS      The entry point is executed successfully.
  @retval other            Some error occurs when executing this entry point.
**/
EFI_STATUS
DrawMenu (MENU_MSG_INFO *TargetMenu, UINT32 *pHeight)
{
  EFI_STATUS Status = EFI_SUCCESS;
  EFI_FONT_DISPLAY_INFO *FontDisplayInfo = NULL;
  EFI_IMAGE_OUTPUT *BltBuffer = NULL;
  EFI_HII_ROW_INFO *RowInfoArray = NULL;
  UINTN RowInfoArraySize;
  CHAR16 FontMessage[MAX_MSG_SIZE];
  UINT32 Height = GetResolutionHeight ();
  UINT32 Width = GetResolutionWidth ();

  if (!Height || !Width) {
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }

  if (TargetMenu->Location >= Height) {
    DEBUG ((EFI_D_ERROR, "Error: Check the CHAR_NUM_PERROW: Y-axis(%d)"
                         " is larger than Y-max(%d)\n",
            TargetMenu->Location, Height));
    Status = EFI_ABORTED;
    goto Exit;
  }

  BltBuffer = AllocateZeroPool (sizeof (EFI_IMAGE_OUTPUT));
  if (BltBuffer == NULL) {
    DEBUG ((EFI_D_ERROR, "Failed to allocate zero pool for BltBuffer.\n"));
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }
  SetBltBuffer (BltBuffer);

  FontDisplayInfo = AllocateZeroPool (sizeof (EFI_FONT_DISPLAY_INFO) + 100);
  if (FontDisplayInfo == NULL) {
    DEBUG (
        (EFI_D_ERROR, "Failed to allocate zero pool for FontDisplayInfo.\n"));
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }
  SetDisplayInfo (TargetMenu, FontDisplayInfo);

  ManipulateMenuMsg (TargetMenu);
  AsciiStrToUnicodeStr (TargetMenu->Msg, FontMessage);

  Status = gBS->LocateProtocol (&gEfiHiiFontProtocolGuid, NULL,
                               (VOID **) &gHiiFont);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  Status = gHiiFont->StringToImage (
      gHiiFont,
      /* Set to 0 for Bitmap mode */
      EFI_HII_DIRECT_TO_SCREEN | EFI_HII_OUT_FLAG_WRAP, FontMessage,
      FontDisplayInfo, &BltBuffer, TargetMenu->X, /* BltX */
      TargetMenu->Location,           /* BltY */
      &RowInfoArray, &RowInfoArraySize, NULL);
  if (Status != EFI_SUCCESS) {
    DEBUG ((EFI_D_ERROR, "Failed to render a string to the display: %r\n",
            Status));
    goto Exit;
  }

  if (pHeight && RowInfoArraySize && RowInfoArray) {
    *pHeight = RowInfoArraySize * RowInfoArray[0].LineHeight;
  }

  /* For Bitmap mode, use EfiBltBufferToVideo, and set DestX,DestY as needed */
  GraphicsOutputProtocol->Blt (GraphicsOutputProtocol, BltBuffer->Image.Bitmap,
                               EfiBltVideoToVideo, 0, /* SrcX */
                               0,                     /* SrcY */
                               0,                     /* DestX */
                               0,                     /* DestY */
                               BltBuffer->Width, BltBuffer->Height,
                               BltBuffer->Width *
                                   sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL));

Exit:
  if (RowInfoArray) {
    FreePool (RowInfoArray);
    RowInfoArray = NULL;
  }

  if (BltBuffer) {
    FreePool (BltBuffer);
    BltBuffer = NULL;
  }

  if (FontDisplayInfo) {
    FreePool (FontDisplayInfo);
    FontDisplayInfo = NULL;
  }
  return Status;
}

/**
  Set the message info
  @param[in]  Msg              Message.
  @param[in]  ScaleFactorType  The scale factor type of the message.
  @param[in]  FgColor          The foreground color of the message.
  @param[in]  BgColor          The background color of the message.
  @param[in]  Attribute        The attribute of the message.
  @param[in]  Location         The location of the message.
  @param[in]  Action           The action of the message.
  @param[out] MenuMsgInfo      The message info.
**/
VOID
SetMenuMsgInfo (MENU_MSG_INFO *MenuMsgInfo,
                CHAR8 *Msg,
                UINT32 ScaleFactorType,
                UINT32 FgColor,
                UINT32 BgColor,
                UINT32 Attribute,
                UINT32 Location,
                UINT32 Action)
{
  gBS->CopyMem (&MenuMsgInfo->Msg, Msg, AsciiStrSize (Msg));
  MenuMsgInfo->ScaleFactorType = ScaleFactorType;
  MenuMsgInfo->FgColor = FgColor;
  MenuMsgInfo->BgColor = BgColor;
  MenuMsgInfo->Attribute = Attribute;
  MenuMsgInfo->Location = Location;
  MenuMsgInfo->Action = Action;
  MenuMsgInfo->X = 0;
}

/**
  Update the background color of the message
  @param[in]  MenuMsgInfo The message info.
  @param[in]  NewBgColor  The new background color of the message.
  @retval EFI_SUCCESS     The entry point is executed successfully.
  @retval other           Some error occurs when executing this entry point.
**/
EFI_STATUS
UpdateMsgBackground (MENU_MSG_INFO *MenuMsgInfo, UINT32 NewBgColor)
{
  MENU_MSG_INFO *target_msg_info = NULL;

  target_msg_info = AllocateZeroPool (sizeof (MENU_MSG_INFO));
  if (target_msg_info == NULL) {
    DEBUG ((EFI_D_ERROR, "Failed to allocate zero pool for message info.\n"));
    return EFI_OUT_OF_RESOURCES;
  }

  SetMenuMsgInfo (target_msg_info, MenuMsgInfo->Msg,
                  MenuMsgInfo->ScaleFactorType, MenuMsgInfo->FgColor,
                  NewBgColor, MenuMsgInfo->Attribute, MenuMsgInfo->Location,
                  MenuMsgInfo->Action);
  DrawMenu (target_msg_info, NULL);

  FreePool (target_msg_info);
  target_msg_info = NULL;

  return EFI_SUCCESS;
}

VOID DrawMenuInit (VOID)
{
  EFI_STATUS Status = EFI_SUCCESS;

  /* Backup the boot logo blt buffer before the screen gets changed */
  Status = BackUpBootLogoBltBuffer ();
  if (Status != EFI_SUCCESS)
    DEBUG ((EFI_D_VERBOSE, "Backup the boot logo blt buffer failed: %r\n",
            Status));

  /* Clear the screen before start drawing menu */
  gST->ConOut->ClearScreen (gST->ConOut);
}
