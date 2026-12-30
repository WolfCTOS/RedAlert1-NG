#include "zipfile.h"
#include "wwfile.h"
#include "wwstd.h"
#include <stdint.h>
#include <string.h>
#include <time.h>

enum
{
    LOCAL_SIGNATURE = 0x04034B50,
    CENTRAL_SIGNATURE = 0x02014B50,
    END_SIGNATURE = 0x06054B50,

    LOCAL_HEADER_SIZE = 30,
    LOCAL_CRC_OFFSET = 14,
    CENTRAL_HEADER_SIZE = 46,
    END_HEADER_SIZE = 22,

    VERSION_NEEDED = 10,
    COPY_BUFFER_SIZE = 16384
};

static void Append_16(std::string& text, unsigned int value)
{
    text += (char)(value & 0xFF);
    text += (char)((value >> 8) & 0xFF);
}

static void Append_32(std::string& text, unsigned int value)
{
    Append_16(text, value & 0xFFFF);
    Append_16(text, value >> 16);
}

static unsigned int Get_16(unsigned char const* data)
{
    return data[0] | (data[1] << 8);
}

static unsigned int Get_32(unsigned char const* data)
{
    return Get_16(data) | (Get_16(data + 2) << 16);
}

static bool Write_All(FileClass& file, std::string const& text)
{
    return file.Write(text.data(), (int)text.size()) == (int)text.size();
}

/*
** The fields that the header of an entry and the directory have in common.
*/
static void Append_Entry_Fields(std::string& text, ZipEntryType const& entry)
{
    time_t now = time(NULL);
    struct tm const* date = localtime(&now);

    Append_16(text, VERSION_NEEDED);
    Append_16(text, 0); // Flags.
    Append_16(text, 0); // Not compressed.
    Append_16(text, (date->tm_hour << 11) | (date->tm_min << 5) | (date->tm_sec / 2));
    Append_16(text, ((date->tm_year - 80) << 9) | ((date->tm_mon + 1) << 5) | date->tm_mday);
    Append_32(text, entry.CRC);
    Append_32(text, entry.Size);
    Append_32(text, entry.Size);
    Append_16(text, (unsigned int)entry.Name.size());
    Append_16(text, 0); // Size of the extra field.
}

static bool Write_Local_Header(FileClass& file, ZipEntriesType& entries, ZipEntryType& entry)
{
    entry.HeaderPosition = 0;
    if (!entries.empty()) {
        entry.HeaderPosition = entries.back().DataPosition + entries.back().Size;
    }
    entry.DataPosition = entry.HeaderPosition + LOCAL_HEADER_SIZE + (int)entry.Name.size();

    std::string header;
    Append_32(header, LOCAL_SIGNATURE);
    Append_Entry_Fields(header, entry);
    header += entry.Name;
    if (!Write_All(file, header)) {
        return false;
    }
    entries.push_back(entry);
    return true;
}

unsigned int Zip_CRC(void const* data, int size, unsigned int crc)
{
    static uint32_t _table[256];

    if (_table[1] == 0) {
        for (uint32_t index = 0; index < 256; index++) {
            uint32_t value = index;
            for (int bit = 0; bit < 8; bit++) {
                value = (value & 1) != 0 ? (value >> 1) ^ 0xEDB88320u : value >> 1;
            }
            _table[index] = value;
        }
    }

    unsigned char const* bytes = (unsigned char const*)data;
    crc = ~crc;
    for (int index = 0; index < size; index++) {
        crc = _table[(crc ^ bytes[index]) & 0xFF] ^ (crc >> 8);
    }
    return ~crc;
}

bool Zip_Add_Entry(FileClass& file, ZipEntriesType& entries, char const* name, void const* data, int size)
{
    ZipEntryType entry;
    entry.Name = name;
    entry.Size = size;
    entry.CRC = Zip_CRC(data, size);
    entry.IsFinished = true;
    return Write_Local_Header(file, entries, entry) && file.Write(data, size) == size;
}

bool Zip_Begin_Entry(FileClass& file, ZipEntriesType& entries, char const* name)
{
    ZipEntryType entry;
    entry.Name = name;
    entry.Size = 0;
    entry.CRC = 0;
    entry.IsFinished = false;
    return Write_Local_Header(file, entries, entry);
}

bool Zip_Finish(FileClass& file, ZipEntriesType& entries, unsigned int crc)
{
    if (entries.empty()) {
        return false;
    }

    int const start = file.Seek(0, SEEK_END);

    ZipEntryType& last = entries.back();
    last.Size = start - last.DataPosition;
    last.CRC = crc;
    last.IsFinished = true;

    std::string directory;
    for (size_t index = 0; index < entries.size(); index++) {
        ZipEntryType const& entry = entries[index];
        Append_32(directory, CENTRAL_SIGNATURE);
        Append_16(directory, VERSION_NEEDED);
        Append_Entry_Fields(directory, entry);
        Append_16(directory, 0); // Size of the comment.
        Append_16(directory, 0); // Number of the disk.
        Append_16(directory, 0); // Internal attributes.
        Append_32(directory, 0); // External attributes.
        Append_32(directory, entry.HeaderPosition);
        directory += entry.Name;
    }

    std::string end;
    Append_32(end, END_SIGNATURE);
    Append_16(end, 0);
    Append_16(end, 0);
    Append_16(end, (unsigned int)entries.size());
    Append_16(end, (unsigned int)entries.size());
    Append_32(end, (unsigned int)directory.size());
    Append_32(end, start);
    Append_16(end, 0);

    std::string sizes;
    Append_32(sizes, last.CRC);
    Append_32(sizes, last.Size);
    Append_32(sizes, last.Size);

    /*
    ** The size goes first. An interruption after that leaves an archive without a directory, which the game can read.
    */
    file.Seek(last.HeaderPosition + LOCAL_CRC_OFFSET, SEEK_SET);
    if (!Write_All(file, sizes)) {
        return false;
    }
    file.Seek(0, SEEK_END);
    return Write_All(file, directory + end);
}

bool Zip_Read_Entries(FileClass& file, ZipEntriesType& entries)
{
    entries.clear();

    int const end = file.Seek(0, SEEK_END);
    int position = 0;

    while (position <= end - 4) {
        unsigned char header[LOCAL_HEADER_SIZE];
        file.Seek(position, SEEK_SET);
        int const length = file.Read(header, sizeof(header));

        if (length >= 4 && (Get_32(header) == CENTRAL_SIGNATURE || Get_32(header) == END_SIGNATURE)) {
            break;
        }

        unsigned int const name_size = Get_16(header + 26);
        if (length != sizeof(header) || Get_32(header) != LOCAL_SIGNATURE || Get_16(header + 6) != 0
            || Get_16(header + 8) != 0 || name_size == 0 || Get_32(header + 18) != Get_32(header + 22)) {
            return false;
        }

        ZipEntryType entry;
        entry.CRC = Get_32(header + 14);
        entry.HeaderPosition = position;
        entry.DataPosition = position + LOCAL_HEADER_SIZE + name_size + Get_16(header + 28);
        if (entry.DataPosition > end || Get_32(header + 18) > (unsigned int)(end - entry.DataPosition)) {
            return false;
        }
        entry.Size = Get_32(header + 18);
        entry.IsFinished = true;

        entry.Name.resize(name_size);
        if (file.Read(&entry.Name[0], name_size) != (int)name_size) {
            return false;
        }

        /*
        ** An entry that is empty although something else than another entry follows was interrupted.
        */
        if (entry.Size == 0 && entry.CRC == 0) {
            unsigned char next[4] = {0};
            file.Seek(entry.DataPosition, SEEK_SET);
            file.Read(next, sizeof(next));
            unsigned int const signature = Get_32(next);
            if (signature != LOCAL_SIGNATURE && signature != CENTRAL_SIGNATURE && signature != END_SIGNATURE) {
                entry.Size = end - entry.DataPosition;
                entry.IsFinished = false;
            }
        }

        entries.push_back(entry);
        position = entry.DataPosition + entry.Size;
    }

    return !entries.empty();
}

ZipEntryType const* Zip_Find_Entry(ZipEntriesType const& entries, char const* name)
{
    for (size_t index = 0; index < entries.size(); index++) {
        if (_stricmp(entries[index].Name.c_str(), name) == 0) {
            return &entries[index];
        }
    }
    return NULL;
}

bool Zip_Calculate_CRC(FileClass& file, ZipEntryType const& entry, unsigned int& crc)
{
    std::string buffer(COPY_BUFFER_SIZE, '\0');
    int left = entry.Size;

    crc = 0;
    file.Seek(entry.DataPosition, SEEK_SET);
    while (left > 0) {
        int const size = left < COPY_BUFFER_SIZE ? left : (int)COPY_BUFFER_SIZE;
        if (file.Read(&buffer[0], size) != size) {
            return false;
        }
        crc = Zip_CRC(buffer.data(), size, crc);
        left -= size;
    }
    return true;
}

bool Zip_Read_Entry(FileClass& file, ZipEntryType const& entry, std::string& data)
{
    data.assign(entry.Size, '\0');
    file.Seek(entry.DataPosition, SEEK_SET);
    if (entry.Size > 0 && file.Read(&data[0], entry.Size) != entry.Size) {
        return false;
    }
    return !entry.IsFinished || Zip_CRC(data.data(), entry.Size) == entry.CRC;
}
