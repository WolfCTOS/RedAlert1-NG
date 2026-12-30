#ifndef ZIPFILE_H
#define ZIPFILE_H

#include <string>
#include <vector>

class FileClass;

/*
** Reading and writing zip archives with uncompressed entries. The game can write the last entry piece by piece, and an
** archive stays readable when the game is interrupted while it does that.
*/
struct ZipEntryType
{
    std::string Name;
    int HeaderPosition;
    int DataPosition;
    int Size;
    unsigned int CRC;
    bool IsFinished; // Was the size and the CRC written? If not, the entry is the last one, up to the end of the file.
};

typedef std::vector<ZipEntryType> ZipEntriesType;

/*
** The CRC-32 that zip archives use. To continue with more data, pass the previous result.
*/
unsigned int Zip_CRC(void const* data, int size, unsigned int crc = 0);

/*
** Adds an entry with the given data to an archive that is opened for writing.
*/
bool Zip_Add_Entry(FileClass& file, ZipEntriesType& entries, char const* name, void const* data, int size);

/*
** Starts the last entry. What is written to the file from now on becomes its data.
*/
bool Zip_Begin_Entry(FileClass& file, ZipEntriesType& entries, char const* name);

/*
** Finishes the last entry, for which the caller has to calculate the CRC, and the archive.
*/
bool Zip_Finish(FileClass& file, ZipEntriesType& entries, unsigned int crc);

/*
** Lists the entries of an archive that is opened for reading. Returns false if it isn't an archive written by the
** functions above.
*/
bool Zip_Read_Entries(FileClass& file, ZipEntriesType& entries);

/*
** Returns NULL if there is no entry with that name.
*/
ZipEntryType const* Zip_Find_Entry(ZipEntriesType const& entries, char const* name);

/*
** Calculates the CRC of the data of an entry. Returns false if it can't be read.
*/
bool Zip_Calculate_CRC(FileClass& file, ZipEntryType const& entry, unsigned int& crc);

/*
** Reads the data of an entry. Returns false if it is damaged.
*/
bool Zip_Read_Entry(FileClass& file, ZipEntryType const& entry, std::string& data);

#endif
