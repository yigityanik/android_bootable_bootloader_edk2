/* Copyright (c) 2016-2020, The Linux Foundation. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 * * Redistributions of source code must retain the above copyright
 *  notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following
 * disclaimer in the documentation and/or other materials provided
 *  with the distribution.
 *   * Neither the name of The Linux Foundation nor the names of its
 * contributors may be used to endorse or promote products derived
 * from this software without specific prior written permission.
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
#include "AutoGen.h"
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/Board.h>
#include <Library/DebugLib.h>
#include <Library/DeviceInfo.h>
#include <Library/DrawUI.h>
#include <Library/FastbootMenu.h>
#include <Library/LinuxLoaderLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MenuKeysDetection.h>
#include <Library/PartitionTableUpdate.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UpdateDeviceTree.h>
#include <Library/BootLinux.h>
#include <Protocol/EFICardInfo.h>
#include <Protocol/EFIVerifiedBoot.h>
#include <Uefi.h>

#ifndef BOOTLOADER_VERSION
#define BOOTLOADER_VERSION "unknown"
#endif

#define FASTBOOT_COLOR_WHITE 0xFFFFFF
#define FASTBOOT_COLOR_RED   0xFF0000
#define FASTBOOT_COLOR_GREEN 0x00FF00
#define FASTBOOT_COLOR_GRAY  0xA3A3A3

#define FASTBOOT_INFO_X           72
#define FASTBOOT_INFO_BASELINE    1300
#define FASTBOOT_TITLE_GAP        20
#define FASTBOOT_WARNING_X        72
#define FASTBOOT_WARNING_Y        1120
#define FASTBOOT_HINT_X           670
#define FASTBOOT_HINT_BASELINE    870
#define FASTBOOT_MENU_MARGIN      140
#define FASTBOOT_MENU_CAP_OFFSET  13

typedef struct {
  UINT16 Id;
  CONST CHAR8 *Name;
} STORAGE_VENDOR;

STATIC CONST STORAGE_VENDOR mStorageVendors[] = {
    {0x0011, "Toshiba"},
    {0x0013, "Micron"},
    {0x0015, "Samsung"},
    {0x0045, "SanDisk"},
    {0x0070, "Kingston"},
    {0x0090, "SK Hynix"},
    {0x009B, "YMTC"},
    {0x00D6, "Foresee"},
    {0x012C, "Micron"},
    {0x0198, "Kioxia"},
    {0x01AD, "SK Hynix"},
    {0x01CE, "Samsung"},
};

STATIC OPTION_MENU_INFO gMenuInfo;
STATIC CONST CHAR8 *mEnterReason = "unknown";

STATIC MENU_MSG_INFO mFastbootOptionTitle[] = {
    {{"Start"},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RESTART},

    {{"Restart Bootloader"},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     FASTBOOT},

    {{"Recovery Mode"},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     RECOVER},

    {{"EDL Mode"},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     EDL},

    {{"Power off"},
     BIG_FACTOR,
     BGR_WHITE,
     BGR_BLACK,
     OPTION_ITEM,
     0,
     POWEROFF},
};

VOID
SetFastbootEnterReason (CONST CHAR8 *Reason)
{
  if (Reason != NULL)
    mEnterReason = Reason;
}

STATIC UINT32
GetPowerKeyY (VOID)
{
  return GetScreenHeight () * 230 / 1000;
}

/**
  Update the fastboot option item
  @param[in] OptionItem  The new fastboot option item
  @param[out] pLocation  The pointer of the location
  @retval EFI_SUCCESS	 The entry point is executed successfully.
  @retval other		 Some error occurs when executing this entry point.
 **/
EFI_STATUS
UpdateFastbootOptionItem (UINT32 OptionItem, UINT32 *pLocation)
{
  UINT32 RightX;
  UINT32 Baseline;
  UINT32 MaxWidth = 0;
  UINT32 Width;
  UINT32 i;

  if (OptionItem >= ARRAY_SIZE (mFastbootOptionTitle))
    return EFI_INVALID_PARAMETER;

  RightX = GetScreenWidth () - FASTBOOT_MENU_MARGIN;
  Baseline = GetPowerKeyY () + FASTBOOT_MENU_CAP_OFFSET;

  for (i = 0; i < ARRAY_SIZE (mFastbootOptionTitle); i++) {
    Width = GetFastbootTextWidth (mFastbootOptionTitle[i].Msg,
                                  FASTBOOT_TEXT_LARGE);
    if (Width > MaxWidth)
      MaxWidth = Width;
  }

  FillRect (RightX - MaxWidth,
            Baseline - GetFastbootTextAscent (FASTBOOT_TEXT_LARGE),
            MaxWidth, GetFastbootTextHeight (FASTBOOT_TEXT_LARGE), BGR_BLACK);

  Width = GetFastbootTextWidth (mFastbootOptionTitle[OptionItem].Msg,
                                FASTBOOT_TEXT_LARGE);

  if (pLocation != NULL)
    *pLocation = Baseline;

  return DrawFastbootText (mFastbootOptionTitle[OptionItem].Msg,
                           FASTBOOT_TEXT_LARGE, RightX - Width, Baseline,
                           FASTBOOT_COLOR_WHITE);
}

STATIC VOID
DrawInfoLine (CONST CHAR8 *Label,
              CONST CHAR8 *Value,
              UINT32 ValueColor,
              UINT32 *Baseline)
{
  UINT32 LabelWidth;

  DrawFastbootText (Label, FASTBOOT_TEXT_LARGE, FASTBOOT_INFO_X, *Baseline,
                    FASTBOOT_COLOR_WHITE);

  LabelWidth = GetFastbootTextWidth (Label, FASTBOOT_TEXT_LARGE);
  DrawFastbootText (Value, FASTBOOT_TEXT_LARGE, FASTBOOT_INFO_X + LabelWidth,
                    *Baseline, ValueColor);

  *Baseline += GetFastbootLineHeight (FASTBOOT_TEXT_LARGE);
}

STATIC VOID
GetDramInfo (CHAR8 *Buffer, UINTN Size)
{
  RamPartitionEntry *RamPartitions = NULL;
  UINT32 NumPartitions = 0;
  UINT64 Total = 0;
  UINT32 i;

  if (EFI_ERROR (ReadRamPartitions (&RamPartitions, &NumPartitions))) {
    AsciiStrCpyS (Buffer, Size, "unknown");
    return;
  }

  for (i = 0; i < NumPartitions; i++)
    Total += RamPartitions[i].AvailableLength;

  AsciiSPrint (Buffer, Size, "%luGB", (Total + SIZE_1GB - 1) / SIZE_1GB);
}

STATIC CONST CHAR8 *
GetStorageVendor (UINT16 Id)
{
  UINTN i;

  for (i = 0; i < ARRAY_SIZE (mStorageVendors); i++) {
    if (mStorageVendors[i].Id == Id)
      return mStorageVendors[i].Name;
  }

  return "unknown";
}

STATIC UINT64
GetStorageSizeGb (MemCardType Type)
{
  HandleInfo HandleInfoList[1];
  UINT32 MaxHandles = ARRAY_SIZE (HandleInfoList);
  PartiSelectFilter HandleFilter;
  EFI_BLOCK_IO_PROTOCOL *BlkIo;
  UINT64 Bytes;
  UINT64 Gb = 1;

  HandleFilter.RootDeviceType =
      Type == UFS ? &gEfiUfsLU0Guid : &gEfiEmmcUserPartitionGuid;
  HandleFilter.PartitionType = NULL;
  HandleFilter.VolumeName = NULL;
  HandleFilter.PartitionLabel = NULL;

  if (EFI_ERROR (GetBlkIOHandles (BLK_IO_SEL_MATCH_ROOT_DEVICE |
                                      BLK_IO_SEL_SELECT_ROOT_DEVICE_ONLY,
                                  &HandleFilter, HandleInfoList,
                                  &MaxHandles)) ||
      MaxHandles == 0)
    return 0;

  BlkIo = HandleInfoList[0].BlkIo;
  if (BlkIo == NULL || BlkIo->Media == NULL)
    return 0;

  Bytes = (BlkIo->Media->LastBlock + 1) * BlkIo->Media->BlockSize;

  while (Gb * SIZE_1GB < Bytes)
    Gb <<= 1;

  return Gb;
}

STATIC VOID
DrawStorageLine (UINT32 *Baseline)
{
  EFI_MEM_CARDINFO_PROTOCOL *CardInfo;
  MEM_CARD_INFO CardInfoData;
  MemCardType Type = CheckRootDeviceType ();
  CONST CHAR8 *Vendor = "unknown";
  CHAR8 Value[MAX_RSP_SIZE];
  UINT64 SizeGb;

  if (Type != EMMC && Type != UFS)
    return;

  if (!EFI_ERROR (gBS->LocateProtocol (&gEfiMemCardInfoProtocolGuid, NULL,
                                       (VOID **)&CardInfo)) &&
      !EFI_ERROR (CardInfo->GetCardInfo (CardInfo, &CardInfoData)))
    Vendor = GetStorageVendor (CardInfoData.mfr_id);

  SizeGb = GetStorageSizeGb (Type);
  if (SizeGb != 0)
    AsciiSPrint (Value, sizeof (Value), "%luGB %a", SizeGb, Vendor);
  else
    AsciiSPrint (Value, sizeof (Value), "%a", Vendor);

  DrawInfoLine (Type == UFS ? "UFS: " : "eMMC: ", Value, FASTBOOT_COLOR_WHITE,
                Baseline);
}

/**
  Draw the fastboot menu
  @param[out] OptionMenuInfo  Fastboot option info
  @retval     EFI_SUCCESS     The entry point is executed successfully.
  @retval     other           Some error occurs when executing this entry point.
 **/
STATIC EFI_STATUS
FastbootMenuShowScreen (OPTION_MENU_INFO *OptionMenuInfo)
{
  EFI_STATUS Status;
  UINT32 Width = GetScreenWidth ();
  UINT32 Height = GetScreenHeight ();
  UINT32 Baseline;
  UINT32 i;
  CHAR8 Serial[MAX_RSP_SIZE] = "";
  CHAR8 Dram[MAX_RSP_SIZE] = "";
  CHAR8 SlotSuffix[MAX_SLOT_SUFFIX_SZ] = "";
  Slot CurrentSlot;

  ZeroMem (&OptionMenuInfo->Info, sizeof (MENU_OPTION_ITEM_INFO));

  OptionMenuInfo->Info.MsgInfo = mFastbootOptionTitle;
  for (i = 0; i < ARRAY_SIZE (mFastbootOptionTitle); i++)
    OptionMenuInfo->Info.OptionItems[i] = i;
  OptionMenuInfo->Info.MenuType = DISPLAY_MENU_FASTBOOT;
  OptionMenuInfo->Info.OptionNum = ARRAY_SIZE (mFastbootOptionTitle);

  FillRect (0, 0, Width, Height, BGR_BLACK);

  DrawFastbootVolumeArrow (0,
                           Height * 245 / 1000 -
                               FASTBOOT_VOLUME_ARROW_SIZE / 2,
                           TRUE);
  DrawFastbootVolumeArrow (0,
                           Height * 315 / 1000 -
                               FASTBOOT_VOLUME_ARROW_SIZE / 2,
                           FALSE);
  DrawFastbootPowerTab (Width - FASTBOOT_POWER_TAB_WIDTH,
                        GetPowerKeyY () - FASTBOOT_POWER_TAB_HEIGHT / 2,
                        TRUE);

  Baseline = FASTBOOT_HINT_BASELINE;
  DrawFastbootText ("Press Volume keys to", FASTBOOT_TEXT_SMALL,
                    FASTBOOT_HINT_X, Baseline, FASTBOOT_COLOR_GRAY);
  Baseline += GetFastbootLineHeight (FASTBOOT_TEXT_SMALL);
  DrawFastbootText ("select different menu", FASTBOOT_TEXT_SMALL,
                    FASTBOOT_HINT_X, Baseline, FASTBOOT_COLOR_GRAY);

  Status = DrawFastbootWarningIcon (FASTBOOT_WARNING_X, FASTBOOT_WARNING_Y);
  if (EFI_ERROR (Status))
    return Status;

  Baseline = FASTBOOT_INFO_BASELINE;
  Status = DrawFastbootText ("Fastboot Mode", FASTBOOT_TEXT_LARGE,
                             FASTBOOT_INFO_X, Baseline, FASTBOOT_COLOR_RED);
  if (EFI_ERROR (Status))
    return Status;
  Baseline += GetFastbootLineHeight (FASTBOOT_TEXT_LARGE) + FASTBOOT_TITLE_GAP;

  BoardSerialNum (Serial, sizeof (Serial));
  GetDramInfo (Dram, sizeof (Dram));

  CurrentSlot = GetCurrentSlotSuffix ();
  UnicodeStrToAsciiStr (CurrentSlot.Suffix, SlotSuffix);

  DrawInfoLine ("Product revision: ", PRODUCT_NAME, FASTBOOT_COLOR_WHITE,
                &Baseline);
  DrawInfoLine ("Bootloader version: ", BOOTLOADER_VERSION,
                FASTBOOT_COLOR_WHITE, &Baseline);
  DrawInfoLine ("Serial number: ", Serial, FASTBOOT_COLOR_WHITE, &Baseline);
  DrawInfoLine ("Secure boot: ", IsSecureBootEnabled () ? "yes" : "no",
                FASTBOOT_COLOR_WHITE, &Baseline);
  DrawInfoLine ("DRAM: ", Dram, FASTBOOT_COLOR_WHITE, &Baseline);
  DrawStorageLine (&Baseline);
  DrawInfoLine ("Boot slot: ",
                SlotSuffix[0] == '_' ? &SlotSuffix[1] : SlotSuffix,
                FASTBOOT_COLOR_WHITE, &Baseline);
  DrawInfoLine ("Device state: ", IsUnlocked () ? "unlocked" : "locked",
                IsUnlocked () ? FASTBOOT_COLOR_RED : FASTBOOT_COLOR_GREEN,
                &Baseline);
  DrawInfoLine ("Enter reason: ", mEnterReason, FASTBOOT_COLOR_WHITE,
                &Baseline);

  return UpdateFastbootOptionItem (
      OptionMenuInfo->Info.OptionItems[OptionMenuInfo->Info.OptionIndex],
      NULL);
}

/* Draw the fastboot menu and start to detect the key's status */
VOID DisplayFastbootMenu (VOID)
{
  EFI_STATUS Status;
  OPTION_MENU_INFO *OptionMenuInfo;

  if (IsEnableDisplayMenuFlagSupported ()) {
    OptionMenuInfo = &gMenuInfo;
    DrawMenuInit ();
    OptionMenuInfo->LastMenuType = OptionMenuInfo->Info.MenuType;

    Status = FastbootMenuShowScreen (OptionMenuInfo);
    if (Status != EFI_SUCCESS) {
      DEBUG ((EFI_D_ERROR, "Unable to show fastboot menu on screen: %r\n",
              Status));
      return;
    }

    MenuKeysDetectionInit (OptionMenuInfo);
    DEBUG ((EFI_D_VERBOSE, "Creating fastboot menu keys detect event\n"));
  } else {
    DEBUG ((EFI_D_INFO, "Display menu is not enabled!\n"));
  }
}
