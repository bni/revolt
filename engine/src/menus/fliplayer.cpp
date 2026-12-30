/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-engine/menus/fliplayer.h"

#include "fs-utils/log/log.h"
#include "fs-utils/io/file.h"
#include "fs-engine/system/system.h"

namespace fs_eng {

FliPlayer::FliPlayer(): 
    fliData_(nullptr), 
    offscreen_(nullptr),
    texture_(g_System.createTexture()) {}

FliPlayer::~FliPlayer() {
    resetPlayer();
}

void FliPlayer::resetPlayer() {
    if (offscreen_) {
        delete[] offscreen_;
        offscreen_ = nullptr;
    }

    if (fliData_) {
        delete[] fliData_;
        fliData_ = nullptr;
        pCurrentFrameOffset_ = nullptr;
    }

    fli_info_.numFrames = 0;
    fli_info_.width = fli_info_.height = 0;
    currentFrameIndex_ = -1;
}

/*!
 * 
 * @param filename 
 * @return 
 */
bool FliPlayer::loadFliData(const std::string &filename) {
    LOG(Log::k_FLG_GFX, "FliPlayer", "loadFliData", ("Loading data from file %s", filename.c_str()))
    size_t size = 0;

    resetPlayer();
    fliData_ = fs_utl::File::loadOriginalFile(filename, size);
    uint8_t *pData = fliData_;

    if (fliData_ == nullptr) {
        FSERR(Log::k_FLG_GFX, "FliPlayer", "loadFliData()", ("Unable to load FLI file %s\n", filename.c_str()));
        return false;
    }

    // Read the fli Header
    fli_info_.size = fs_utl::READ_LE_UINT32(pData);
    pData += 4;
    fli_info_.type = fs_utl::READ_LE_UINT16(pData);
    pData += 2;
    fli_info_.numFrames = fs_utl::READ_LE_UINT16(pData);
    pData += 2;
    fli_info_.width = fs_utl::READ_LE_UINT16(pData);
    pData += 2;
    fli_info_.height = fs_utl::READ_LE_UINT16(pData);
    // Move to the first frame
    pCurrentFrameOffset_ = pData + 2;

    if (fli_info_.type != 0xAF12) {     //simple check to verify it is indeed a (Bullfrog) FLI
        FSERR(Log::k_FLG_GFX, "FliPlayer", "loadFliData()", ("Attempted to load non-FLI data (type = 0x%04X)\n", fli_info_.type));
        resetPlayer();

        return false;
    }

    assert(fli_info_.width == 320 && fli_info_.height == 200);
    offscreen_ = new uint8_t[fli_info_.width * fli_info_.height];

    return texture_->createStreamingTexture(fli_info_.width, fli_info_.height);
}

bool FliPlayer::isValidChunk(uint16_t type) {
    //Even though it may be a valid chunk type, only return true if we know how to deal with it
    switch (type) {
    case 4:                    //COLOR_256
    case 7:                    //DELTA_FLC (FLI_SS2)
    case 15:                   //BYTE_RUN
    case 0xF1FA:               //FRAME_TYPE
        return true;

    default:
        FSERR(Log::k_FLG_GFX, "FliPlayer", "isValidChunk()", ("ERROR: isValidChunk(0x%04X) is NOT a valid chunk\n", type));
        return false;
    }
}

ChunkHeader FliPlayer::readChunkHeader(uint8_t * mem) {
    ChunkHeader head;
    head.size = fs_utl::READ_LE_UINT32(mem + 0);
    head.type = fs_utl::READ_LE_UINT16(mem + 4);
    return head;
}

FrameTypeChunkHeader FliPlayer::readFrameTypeChunkHeader(ChunkHeader chunkHead,
        uint8_t *&mem) {
    FrameTypeChunkHeader head;

    head.header = chunkHead;
    mem += 6;
    head.numChunks = fs_utl::READ_LE_UINT16(mem);
    mem += 2;
    head.delay = fs_utl::READ_LE_UINT16(mem);
    mem += 2;
    head.reserved = fs_utl::READ_LE_UINT16(mem);
    mem += 2;
    head.widthOverride = fs_utl::READ_LE_UINT16(mem);
    mem += 2;
    head.heightOverride = fs_utl::READ_LE_UINT16(mem);
    mem += 2;

    return head;
}

void FliPlayer::decodeByteRun(uint8_t *data) {
    auto ptr = (uint8_t *) offscreen_;
    while (ptr - offscreen_ < fli_info_.width * fli_info_.height) {
        uint8_t chunks = *data++;
        while (chunks--) {
            int8_t count = *data++;
            if (count > 0) {
                while (count--) {
                    *ptr++ = *data;
                }
                data++;
            } else {
                uint8_t copyBytes = -count;
                memcpy(ptr, data, copyBytes);
                ptr += copyBytes;
                data += copyBytes;
            }
        }
    }
}

#define OP_PACKETCOUNT      0
#define OP_UNDEFINED        1
#define OP_LASTPIXEL        2
#define OP_LINESKIPCOUNT    3

void FliPlayer::decodeDeltaFLC(uint8_t *data) {
    uint16_t linesInChunk = fs_utl::READ_LE_UINT16(data);
    data += 2;
    uint16_t currentLine = 0;
    uint16_t packetCount = 0;

    while (linesInChunk--) {
        uint16_t opcode;

        // First process all the opcodes.
        do {
            opcode = fs_utl::READ_LE_UINT16(data);
            data += 2;

            switch ((opcode >> 14) & 3) {
            case OP_PACKETCOUNT:
                packetCount = opcode;
                break;
            case OP_UNDEFINED:
                break;
            case OP_LASTPIXEL:
                *(uint8_t *) (offscreen_ + currentLine * fli_info_.width +
                            (fli_info_.width - 1)) = opcode & 0xFF;
                break;
            case OP_LINESKIPCOUNT:
                currentLine += -(int16_t) opcode;
                break;
            }
        } while (((opcode >> 14) & 3) != OP_PACKETCOUNT);

        uint16_t column = 0;

        //Now interpret the RLE data
        while (packetCount--) {
            column += *data++;
            auto rleCount = (int8_t) * data++;

            if (rleCount > 0) {
                memcpy((void *) (offscreen_ +
                                 currentLine * fli_info_.width + column),
                       data, rleCount * 2);
                data += rleCount * 2;
                column += rleCount * 2;
            }
            else if (rleCount < 0) {
                uint16_t dataWord = *(uint16_t *) data;
                data += 2;
                for (int i = 0; i < -(int16_t) rleCount; ++i) {
                    *(uint16_t *) (offscreen_ +
                                 currentLine * fli_info_.width + column +
                                 i * 2) = dataWord;
                }

                column += -(int16_t) rleCount * 2;
            }
            else {            // End of cutscene ?
                return;
            }
        }

        currentLine++;
    }
}


#define FRAME_TYPE  0xF1FA
#define CHUNK_HEADER_SIZE 6

/*!
 * Read the current frame content from loaded FLI file.
 * @param nbColor Set to non zero only for the first frame where palette is loaded
 * @return index of the decoded frame or -1 if any error
 */
int FliPlayer::decodeFrame(int &nbColor) {
    FrameTypeChunkHeader frameHeader;
    ChunkHeader cHeader = readChunkHeader(pCurrentFrameOffset_);
    currentFrameIndex_++;
    nbColor = 0;
    do {
        switch (cHeader.type) {
        case 4:
            setPalette(pCurrentFrameOffset_ + CHUNK_HEADER_SIZE, nbColor);
            //g_System.setPalette8b3(palette_);
            break;
        case 7:
            decodeDeltaFLC(pCurrentFrameOffset_ + CHUNK_HEADER_SIZE);
            break;
        case 15:
            decodeByteRun(pCurrentFrameOffset_ + CHUNK_HEADER_SIZE);
            break;
        case FRAME_TYPE:
            frameHeader = readFrameTypeChunkHeader(cHeader, pCurrentFrameOffset_);
            fli_info_.numFrames--;
            //printf("Frames Remaining: %d\n", fli_info_.numFrames);
            break;
        default:
            break;
        }

        if (cHeader.type != FRAME_TYPE)
            pCurrentFrameOffset_ += cHeader.size;

        cHeader = readChunkHeader(pCurrentFrameOffset_);

    } while (isValidChunk(cHeader.type) && cHeader.type != FRAME_TYPE);

    if (isValidChunk(cHeader.type)) {
        copyCurrentFrameToScreen();
    } else {
        currentFrameIndex_ = -1;
    }

    return currentFrameIndex_;
}

void FliPlayer::setPalette(uint8_t *mem, int &nbColor) {
    // The number of packets to define the palette changes
    uint16_t numPackets = fs_utl::READ_LE_UINT16(mem);
    mem += 2;

    if (0 == fs_utl::READ_LE_UINT16(mem)) {     //set the whole palette
        nbColor = 256;
        mem += 2;
        for (int i = 0; i < 256; ++i) {
            // store colors as FSColor
            colorPalette_[i] = {
                (uint8_t) ((mem[i * 3] << 2) | (mem[i * 3] & 3)),   // red
                (uint8_t) ((mem[i * 3 + 1] << 2) | (mem[i * 3 + 1] & 3)),   // green
                (uint8_t) ((mem[i * 3 + 2] << 2) | (mem[i * 3 + 2] & 3)),   // blue
                0xFF    // always opaque
            };
        }
    }
    else { // Only update some colors
        // Used to keep track of the next index to update in the palette
        // we start at index 0
        uint8_t palPos = 0;

        while (numPackets--) {
            //Each packet is composed of a first byte that indicate how many
            // index to skip
            palPos += *mem++;
            // second byte is how many contiguous index to change
            uint8_t nbColorToUpdate = *mem++;
            // and then the list of new colors for those index
            for (int i = 0; i < nbColorToUpdate; ++i) {
                // store colors as FSColor
                colorPalette_[palPos + i] = {
                    (uint8_t) ((mem[i * 3] << 2) | (mem[i * 3] & 3)),   // red
                    (uint8_t) ((mem[i * 3 + 1] << 2) | (mem[i * 3 + 1] & 3)),   // green
                    (uint8_t) ((mem[i * 3 + 2] << 2) | (mem[i * 3 + 2] & 3)),   // blue
                    0xFF    // always opaque
                };
            }
            palPos += nbColorToUpdate;
            mem += nbColorToUpdate * 3;
        }
    }
}

/*!
 * Update the texture with the current frame.
 */
void FliPlayer::copyCurrentFrameToScreen() {
    texture_->updateStreamingTexture(offscreen_, colorPalette_);
}

/*!
 * Render the current frame which is in the texture.
 */
void FliPlayer::renderFrame() {
    texture_->renderStretch({0, 0}, {0, 0}, fli_info_.width, fli_info_.height, 2);
}

}
