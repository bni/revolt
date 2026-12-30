/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2026  Benoit Blancard <benblan@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#ifndef ORIGINAL_SAVE_H
#define ORIGINAL_SAVE_H

#include <cstdint>
#include <string>
#include <vector>

namespace fs_utl {

/*!
 * Reader/writer for the original DOS savegame format (`synd/save/NN.gam`).
 *
 * The file is a fixed-size, little-endian image of six globals, with no header
 * and no version. It is written by `ASM_save_player` (0x38420) and read by
 * `ASM_load_player` (0x38350) in `re/syndre.sx`:
 *
 *   offset  size   content
 *   0       20     slot name
 *   20      8376   players[8]         (8 x 1047)
 *   8396    500    country_states[50] (50 x 10)
 *   8896    10020  weapons[20]        (20 x 501)
 *   18916   8838   cybmods[18]        (18 x 491)
 *   27754   489    research
 *   28243   4      selected_team
 *   ------------------------------------------
 *   total   28247
 *
 * Only the fields the port actually owns are exposed with typed accessors. Every
 * other byte is preserved verbatim, so an original save can be loaded, patched
 * and written back without decoding the weapon/mod/research records.
 *
 * See `re/docs/17-save-format.md` for the full analysis.
 */
class OriginalSaveGame {
public:
    //! Fixed layout constants (see the file comment).
    static constexpr size_t kNameSize      = 20;
    static constexpr size_t kPlayerCount   = 8;
    static constexpr size_t kPlayerSize    = 1047;
    static constexpr size_t kPlayersSize   = kPlayerCount * kPlayerSize;   // 8376
    static constexpr size_t kCountryCount  = 50;
    static constexpr size_t kCountrySize   = 10;
    static constexpr size_t kCountriesSize = kCountryCount * kCountrySize; // 500
    static constexpr size_t kWeaponCount   = 20;
    static constexpr size_t kWeaponSize    = 501;
    static constexpr size_t kWeaponsSize   = kWeaponCount * kWeaponSize;   // 10020
    static constexpr size_t kModCount      = 18;
    static constexpr size_t kModSize       = 491;
    static constexpr size_t kModsSize      = kModCount * kModSize;         // 8838
    static constexpr size_t kResearchSize  = 489;
    static constexpr size_t kTeamSize      = 4;

    static constexpr size_t kPlayersOffset  = kNameSize;                       // 20
    static constexpr size_t kCountriesOffset = kPlayersOffset + kPlayersSize;  // 8396
    static constexpr size_t kWeaponsOffset  = kCountriesOffset + kCountriesSize; // 8896
    static constexpr size_t kModsOffset     = kWeaponsOffset + kWeaponsSize;   // 18916
    static constexpr size_t kResearchOffset = kModsOffset + kModsSize;         // 27754
    static constexpr size_t kTeamOffset     = kResearchOffset + kResearchSize; // 28243
    static constexpr size_t kTotalSize      = kTeamOffset + kTeamSize;         // 28247

    //! Byte offsets inside one `players[slot]` record.
    static constexpr size_t kMoneyOffset   = 0x00;
    static constexpr size_t kTicksOffset   = 0x04;
    static constexpr size_t kDayOffset     = 0x08;
    static constexpr size_t kYearOffset    = 0x0a;
    //! Logo id, decoded from the `draw_logo` argument order (0x10).
    static constexpr size_t kLogoOffset    = 0x10;
    //! Logo colour index (`draw_logo` second argument).
    static constexpr size_t kColourOffset  = 0x0f;
    //! Personal/user name (the "your name" field).
    static constexpr size_t kUserOffset    = 0x11;
    //! Company name (the "company" field).
    static constexpr size_t kCompanyOffset = 0x23;
    static constexpr size_t kNameSlotSize  = 18; // company/user name bytes

    //! Agent roster: 18 fixed 40-byte records starting at `players+0x11d`.
    static constexpr size_t kAgentsOffset    = 0x11d;
    static constexpr size_t kAgentCount      = 18;
    static constexpr size_t kAgentSize       = 40;
    static constexpr size_t kAgentNameOffset = 0x00;
    static constexpr size_t kAgentFlagsOffset  = 0x01; //!< 0x0010 when present, 0xffff when empty
    //! Mod/gender bitfield: bit 0 = female; six 2-bit mod-version fields
    //! (0 none, 1 V1, 2 V2, 3 V3) at `kModShifts`.
    static constexpr size_t kAgentModFieldOffset = 0x03;
    static constexpr size_t kAgentTeamOffset = 0x07;
    /*!
     * Bit shift of each `Mod::EModType`'s version field inside the mod field.
     * Order decoded from the six blocks around `syndre.sx` 22126..22508:
     * Legs/Arms/Chest/Heart/Brain/Eyes at bits 1/3/5/7/9/11.
     */
    static constexpr int kModShifts[6] = {1, 3, 5, 7, 11, 9};
    //! Per-agent equip grid: 8 entries of {ammo word, weapon-code word}.
    static constexpr size_t kAgentSlotsOffset = 0x08;
    static constexpr size_t kAgentSlotCount  = 8;
    static constexpr size_t kAgentSlotSize   = 4;
    //! Name index meaning "empty agent slot".
    static constexpr uint8_t kEmptyAgent     = 0xff;

    //! Byte offsets inside one `country_states[i]` record.
    static constexpr size_t kHappinessOffset = 0x00;
    static constexpr size_t kOwnerOffset     = 0x02;
    static constexpr size_t kEffTaxOffset    = 0x03;
    static constexpr size_t kPlanTaxOffset   = 0x04;
    static constexpr size_t kPopulationOffset = 0x06;

    //! A zeroed, in-memory savegame image.
    OriginalSaveGame();

    /*!
     * Fills the image with the fresh-game static template: the original
     * `weapons`/`cybmods`/`research` tables and the unused player records.
     * `players[0]` and `country_states` are left zero and must be filled by
     * the caller (the port does that in `patchOriginalSave`).
     */
    void loadStaticTemplate();

    //! True if `size` is exactly the original savegame size.
    static bool isOriginalSave(const void *data, size_t size);
    //! True if the file at `path` is exactly the original savegame size.
    static bool isOriginalSave(const std::string &path);

    bool load(const std::string &path);
    bool load(const uint8_t *data, size_t size);
    bool save(const std::string &path) const;

    const std::vector<uint8_t> &bytes() const { return data_; }
    std::vector<uint8_t> &bytes() { return data_; }

    // --- slot name ---------------------------------------------------------
    std::string name() const;
    void setName(const std::string &name);

    // --- players[8] --------------------------------------------------------
    uint8_t *player(int slot) { return data_.data() + kPlayersOffset + slot * kPlayerSize; }
    const uint8_t *player(int slot) const { return data_.data() + kPlayersOffset + slot * kPlayerSize; }

    uint32_t playerMoney(int slot) const;
    void setPlayerMoney(int slot, uint32_t money);
    uint32_t playerTicks(int slot) const;
    void setPlayerTicks(int slot, uint32_t ticks);
    uint16_t playerDay(int slot) const;
    void setPlayerDay(int slot, uint16_t day);
    uint16_t playerYear(int slot) const;
    void setPlayerYear(int slot, uint16_t year);
    std::string playerCompany(int slot) const;
    void setPlayerCompany(int slot, const std::string &name);
    std::string playerUser(int slot) const;
    void setPlayerUser(int slot, const std::string &name);

    //! Logo id (`players+0x0f`).
    uint8_t playerLogo(int slot) const;
    void setPlayerLogo(int slot, uint8_t logo);
    //! Logo colour (`players+0x10`).
    uint8_t playerColour(int slot) const;
    void setPlayerColour(int slot, uint8_t colour);

    //! Agent name index (0..68, `kEmptyAgent` when the slot is empty).
    uint8_t agentNameIndex(int slot, int agent) const;
    void setAgentNameIndex(int slot, int agent, uint8_t nameIndex);
    //! Team/selected slot (1..4, 0 when the agent is not selected).
    uint8_t agentTeamSlot(int slot, int agent) const;
    void setAgentTeamSlot(int slot, int agent, uint8_t teamSlot);

    void setAgentFlags(int slot, int agent, uint16_t flags);
    //! The `+0x03` mod/gender bitfield (`kModShifts`, bit 0 = female).
    uint16_t agentModField(int slot, int agent) const;
    void setAgentModField(int slot, int agent, uint16_t field);

    //! Ammo/count of equip-grid entry `index` (0..7).
    uint16_t agentWeaponAmmo(int slot, int agent, int index) const;
    void setAgentWeaponAmmo(int slot, int agent, int index, uint16_t ammo);
    //! Original weapon code of equip-grid entry `index` (0 = empty).
    uint16_t agentWeaponCode(int slot, int agent, int index) const;
    void setAgentWeaponCode(int slot, int agent, int index, uint16_t code);

    // --- country_states[50] ------------------------------------------------
    uint8_t *country(int index) { return data_.data() + kCountriesOffset + index * kCountrySize; }
    const uint8_t *country(int index) const { return data_.data() + kCountriesOffset + index * kCountrySize; }

    int16_t countryHappiness(int index) const;
    void setCountryHappiness(int index, int16_t value);
    uint8_t countryOwner(int index) const;
    void setCountryOwner(int index, uint8_t value);
    uint8_t countryEffectiveTax(int index) const;
    void setCountryEffectiveTax(int index, uint8_t value);
    uint8_t countryPlannedTax(int index) const;
    void setCountryPlannedTax(int index, uint8_t value);
    uint32_t countryPopulation(int index) const;
    void setCountryPopulation(int index, uint32_t value);

    // --- selected_team[4] --------------------------------------------------
    uint8_t teamMember(int index) const;
    void setTeamMember(int index, uint8_t value);

    // --- research blob (`data_55594`, 489 bytes) ---------------------------
    //! Byte offsets inside the research blob (see re/docs/17-save-format.md).
    static constexpr size_t kResearchStateOffset  = 0x00; //!< data_55594 (2 = idle)
    static constexpr size_t kResearchKindOffset   = 0x01; //!< data_55595 (0 none, 1 mods, 2 weapons)
    static constexpr size_t kResearchTargetOffset = 0x02; //!< data_55596 (weapons/cybmods index)
    static constexpr size_t kResearchCoeffOffset  = 0x03; //!< data_55597 dword (-1 = none)
    static constexpr size_t kResearchBaseOffset   = 0x07; //!< data_5559b word (minFund)
    static constexpr size_t kResearchGridOffset   = 0x09; //!< data_5559d 10x24 cumulative words
    static constexpr int    kResearchGridCells    = 240;

    uint8_t researchState() const;
    void setResearchState(uint8_t value);
    uint8_t researchKind() const;
    void setResearchKind(uint8_t value);
    uint8_t researchTarget() const;
    void setResearchTarget(uint8_t value);
    int32_t researchCoeff() const;
    void setResearchCoeff(int32_t value);
    uint16_t researchBase() const;
    void setResearchBase(uint16_t value);
    //! Cell of the `data_5559d` grid (row-major, 0..239).
    uint16_t researchGridCell(int index) const;
    void setResearchGridCell(int index, uint16_t value);

    // --- little-endian primitives (usable by the mapper) -------------------
    uint8_t  read8(size_t offset) const;
    uint16_t read16(size_t offset) const;
    uint32_t read32(size_t offset) const;
    void write8(size_t offset, uint8_t value);
    void write16(size_t offset, uint16_t value);
    void write32(size_t offset, uint32_t value);

private:
    //! The full 28247-byte image.
    std::vector<uint8_t> data_;
};

} // namespace fs_utl

#endif // ORIGINAL_SAVE_H
