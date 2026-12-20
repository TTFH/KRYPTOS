#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <numeric>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;

constexpr int DECK_SIZE = 83;

// Maps deck slots to characters and back. '\0' marks an unused slot.
class Alphabet {
private:
	array<char, DECK_SIZE> table;
public:
	Alphabet() : table() {
		for (int i = 0; i < 26; i++) {
			table[25 - i] = static_cast<char>('a' + i);
			table[47 + i] = static_cast<char>('A' + i);
		}
		for (int i = 0; i < 10; i++)
			table[73 + i] = static_cast<char>('0' + i);
		table[26] = '.';
		table[27] = ',';
		table[28] = ' ';
		table[33] = '?';
	}

	char charAt(int slot) const {
		return table[slot];
	}

	// Returns the slot for a character, or -1 if it is not in the alphabet.
	int slotOf(char c) const {
		if (c == '\0')
			return -1;
		for (int slot = 0; slot < DECK_SIZE; slot++)
			if (table[slot] == c)
				return slot;
		return -1;
	}
};

static int powi(int base, unsigned int exp) {
	int result = 1;
	while (exp > 0) {
		if (exp & 1)
			result *= base;
		base *= base;
		exp >>= 1;
	}
	return result;
}

// The cipher state: a deck of cards that is rearranged after every symbol.
class Deck {
private:
	vector<int> cards;

	void shuffle() {
		const uint64_t multiplier = powi(7, 5);
		const uint64_t modulus = 0x7FFFFFFF;
		uint64_t state = 0b1110000000000100011001100110;

		for (int i = DECK_SIZE - 1; i > 0; i--) {
			state = (multiplier * state) % modulus;
			const int j = static_cast<int>((static_cast<uint64_t>(i) * state + modulus / 2) / modulus);
			swap(cards[i], cards[j]);
		}
	}

	void interleave() {
		const int half = DECK_SIZE / 2;
		vector<int> next(DECK_SIZE);
		for (int i = 0; i <= half; i++) {
			next[2 * i] = cards[half + i];
			if (i < half)
				next[2 * i + 1] = cards[i];
		}
		cards.swap(next);
	}
public:
	// Starts from a fixed set shuffle.
	Deck() : cards(DECK_SIZE) {
		iota(cards.begin(), cards.end(), 0);
		shuffle();
	}

	int cardAt(int slot) const {
		return cards[slot];
	}

	// The card must be in the range [0, DECK_SIZE).
	int slotOf(int card) const {
		return static_cast<int>(find(cards.begin(), cards.end(), card) - cards.begin());
	}

	// Moves the bottom card to position `slot`, then interleaves the two halves.
	void advance(int slot) {
		const int last = cards.back();
		cards.pop_back();
		cards.insert(cards.begin() + slot, last);
		interleave();
	}
};

// Converts between plaintext and card values. Each call starts with a fresh deck.
class Cipher {
private:
	Alphabet alphabet;
	static string describe(char c) {
		return c == '\n' ? string("line break") : "\"" + string(1, c) + "\"";
	}
public:
	string decode(const vector<int>& cards) const {
		if (cards.empty())
			throw runtime_error("No eye symbols found.");
		Deck deck;
		string text;
		for (const int card : cards) {
			if (card < 0 || card >= DECK_SIZE)
				throw runtime_error("Invalid card value: " + to_string(card));
			const int slot = deck.slotOf(card);
			const char c = alphabet.charAt(slot);
			if (c == '\0')
				throw runtime_error("Sequence maps to unused cipher slot " + to_string(slot));
			text += c;
			deck.advance(slot);
		}
		return text;
	}

	vector<int> encode(const string& text) const {
		if (text.empty())
			throw runtime_error("No text to encode.");
		Deck deck;
		vector<int> cards;
		for (const char c : text) {
			const int slot = alphabet.slotOf(c);
			if (slot < 0)
				throw runtime_error("Unsupported character " + describe(c) + ". Use letters, digits, spaces, and . , ? only.");
			cards.push_back(deck.cardAt(slot));
			deck.advance(slot);
		}
		return cards;
	}
};

// The textual "eye row" format: base-5 digits laid out in staggered line pairs.
class EyeRows {
private:
	static const size_t SYMBOLS_PER_ROW = 26;

	// Combines three base-5 digit characters into a card value.
	static int fromBase5(char a, char b, char c) {
		return (a - '0') * 25 + (b - '0') * 5 + (c - '0');
	}

	static string toBase5(int value) {
		string digits;
		digits += static_cast<char>('0' + value / 25);
		digits += static_cast<char>('0' + value / 5 % 5);
		digits += static_cast<char>('0' + value % 5);
		return digits;
	}

	static void addCard(int value, vector<int>& cards) {
		if (value >= DECK_SIZE)
			throw runtime_error("Invalid eye combination (" + to_string(value) + ").");
		cards.push_back(value);
	}

	// Reads one pair of lines. Every 3 columns hold an upright and a flipped symbol.
	static void parsePair(const string& upper, const string& lower, vector<int>& cards) {
		if (!isBase5(upper) || !isBase5(lower))
			throw runtime_error("Rows must contain only base 5 digits.");
		if (upper.size() < lower.size() || upper.size() - lower.size() > 1)
			throw runtime_error("Rows do not have a valid staggered layout.");

		for (size_t k = 0; k < upper.size(); k += 3) {
			if (k + 1 >= upper.size() || k >= lower.size())
				throw runtime_error("Incomplete inverted triangle.");
			addCard(fromBase5(upper[k], upper[k + 1], lower[k]), cards);

			if (k + 2 < upper.size()) {
				if (k + 2 >= lower.size())
					throw runtime_error("Incomplete triangle.");
				addCard(fromBase5(lower[k + 2], lower[k + 1], upper[k + 2]), cards);
			}
		}
	}
public:
	static vector<int> parse(const string& source) {
		vector<string> lines;
		for (const string& line : splitLines(source)) {
			if (!line.empty())
				lines.push_back(move(line));
		}
		if (lines.empty())
			throw runtime_error("No eye rows on input.");
		if (lines.size() % 2 != 0)
			throw runtime_error("Eye rows must be supplied as pairs of lines.");
		vector<int> cards;
		for (size_t row = 0; row < lines.size(); row += 2)
			parsePair(lines[row], lines[row + 1], cards);
		return cards;
	}

	static string typeset(const vector<int>& cards) {
		string result;
		for (size_t start = 0; start < cards.size(); start += SYMBOLS_PER_ROW) {
			const size_t end = min(cards.size(), start + SYMBOLS_PER_ROW);
			string upper, lower;
			for (size_t i = start; i < end; i++) {
				const bool flipped = (i - start) % 2 == 1;
				string digits = toBase5(cards[i]);
				// Odd-numbered symbols are stored in reverse order.
				if (flipped)
					reverse(digits.begin(), digits.end());
				const size_t cut = flipped ? 1 : 2;
				upper += digits.substr(0, cut);
				lower += digits.substr(cut);
			}
			if (start > 0)
				result += '\n';
			result += upper + '\n' + lower;
		}
		return result;
	}

	static vector<string> splitLines(const string& source) {
		vector<string> lines;
		size_t start = 0;
		while (start < source.size()) {
			size_t end = source.find('\n', start);
			if (end == string::npos)
				end = source.size();
			string line = source.substr(start, end - start);
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			lines.push_back(move(line));
			start = end + 1;
		}
		return lines;
	}

	static bool isBase5(const string& s) {
		return !s.empty() && s.find_first_not_of("01234") == string::npos;
	}
};

class EyeRenderer {
private:
	static const int CHAR_WIDTH = 2;
	static const int EYE_WIDTH = 11;
	static const int EYE_HEIGHT = 7;
	static const int STRIDE_X = 12;
	static const int STRIDE_Y = 7;
	static const int ROW_OFFSET = 6;
	static const char* MASKS[5][EYE_HEIGHT];
	using Image = vector<vector<uint8_t>>;

	static Image buildPixels(const string& rows) {
		vector<string> lines;
		for (const string& line : EyeRows::splitLines(rows))
			if (!line.empty())
				lines.push_back(line);
		if (lines.empty())
			return Image();

		int width = 0;
		for (size_t row = 0; row < lines.size(); row++) {
			const int lastColumn = static_cast<int>(lines[row].size()) - 1;
			width = max(width, rowOffset(row) + lastColumn * STRIDE_X + EYE_WIDTH);
		}
		const int height = (static_cast<int>(lines.size()) - 1) * STRIDE_Y + EYE_HEIGHT;
		Image pixels(height, vector<uint8_t>(width, false));

		for (size_t row = 0; row < lines.size(); row++) {
			const string& line = lines[row];
			if (!EyeRows::isBase5(line))
				continue;
			const int top = static_cast<int>(row) * STRIDE_Y;
			for (size_t col = 0; col < line.size(); col++) {
				const int left = rowOffset(row) + static_cast<int>(col) * STRIDE_X;
				drawEye(pixels, line[col] - '0', left, top);
			}
		}
		return pixels;
	}

	// Every second line is shifted right to produce the staggered layout.
	static int rowOffset(size_t row) {
		return static_cast<int>(row % 2) * ROW_OFFSET;
	}

	static void drawEye(Image& pixels, int digit, int left, int top) {
		for (int y = 0; y < EYE_HEIGHT; y++)
			for (int x = 0; x < EYE_WIDTH; x++)
				if (MASKS[digit][y][x] == '#')
					pixels[top + y][left + x] = true;
	}
public:
	// Renders the image as UTF-8 text, using U+2588 (full block) for black pixels.
	static string render(const string& rows) {
		const char* const block = "\xE2\x96\x88";
		const Image pixels = buildPixels(rows);

		string result;
		for (size_t y = 0; y < pixels.size(); y++) {
			// Stop at the last black pixel so lines have no trailing spaces.
			size_t end = pixels[y].size();
			while (end > 0 && !pixels[y][end - 1])
				end--;
			for (size_t x = 0; x < end; x++)
				for (int n = 0; n < CHAR_WIDTH; n++)
					result += pixels[y][x] ? block : " ";
			result += '\n';
		}
		return result;
	}
};

const char* EyeRenderer::MASKS[5][EYE_HEIGHT] = {
	{
		"....###....",
		"..##...##..",
		".#...#...#.",
		"#...###...#",
		".#...#...#.",
		"..##...##..",
		"....###....",
	},
	{
		"....###....",
		"..##.#.##..",
		".#..###..#.",
		"#....#....#",
		".#.......#.",
		"..##...##..",
		"....###....",
	},
	{
		"....###....",
		"..##...##..",
		".#....#..#.",
		"#....###..#",
		".#....#..#.",
		"..##...##..",
		"....###....",
	},
	{
		"....###....",
		"..##...##..",
		".#.......#.",
		"#....#....#",
		".#..###..#.",
		"..##.#.##..",
		"....###....",
	},
	{
		"....###....",
		"..##...##..",
		".#..#....#.",
		"#..###....#",
		".#..#....#.",
		"..##...##..",
		"....###....",
	},
};

class File {
private:
	FILE* handle;
public:
	File(const char* path, const char* mode) : handle(fopen(path, mode)) {}
	~File() {
		if (handle)
			fclose(handle);
	}
	File(const File&) = delete;
	File& operator=(const File&) = delete;

	bool isOpen() const {
		return handle != nullptr;
	}

	string readAll() {
		string contents;
		char buffer[4096];
		size_t count = 0;
		while ((count = fread(buffer, 1, sizeof(buffer), handle)) > 0)
			contents.append(buffer, count);
		if (ferror(handle))
			throw runtime_error("Could not read the input file.");
		return contents;
	}

	void write(const string& contents) {
		if (fwrite(contents.data(), 1, contents.size(), handle) != contents.size())
			throw runtime_error("Could not write the output file.");
	}
};

class Application {
private:
	Cipher cipher;

	static void printUsage(const char* program) {
		fprintf(stderr, "Usage:\n");
		fprintf(stderr, "\t%s -encode <output.txt>\n", program);
		fprintf(stderr, "\t%s -decode <input.txt>\n", program);
	}

	static string readLine() {
		string line;
		for (int c = getchar(); c != EOF && c != '\n'; c = getchar())
			line += static_cast<char>(c);
		return line;
	}

	void encode(const char* path) const {
		printf("Enter message to encode:\n");
		fflush(stdout);
		const string encoded = EyeRows::typeset(cipher.encode(readLine()));
		printf("\n");
		printf("%s\n", encoded.c_str());

		File file(path, "wb");
		if (!file.isOpen())
			throw runtime_error("Could not open " + string(path) + " for writing.");
		file.write(EyeRenderer::render(encoded));
	}

	void decode(const char* path) const {
		File file(path, "r");
		if (!file.isOpen())
			throw runtime_error("Could not open " + string(path) + " for reading.");
		const string plaintext = cipher.decode(EyeRows::parse(file.readAll()));
		printf("%s\n", plaintext.c_str());
	}
public:
	int run(int argc, char* argv[]) const {
		if (argc < 2) {
			printUsage(argv[0]);
			return 1;
		}
		const string mode = argv[1];
		if (mode == "-encode") {
			if (argc < 3)
				throw runtime_error("Error: Missing filename.");
			encode(argv[2]);
			return 0;
		} else if (mode == "-decode") {
			if (argc < 3)
				throw runtime_error("Error: Missing filename.");
			decode(argv[2]);
			return 0;
		} else {
			fprintf(stderr, "Error: Unknown mode '%s'.\n", mode.c_str());
			fprintf(stderr, "Use -encode or -decode <filename.txt>.\n");
			return 1;
		}
	}
};

int main(int argc, char* argv[]) {
	try {
		return Application().run(argc, argv);
	} catch (const exception& error) {
		fprintf(stderr, "Error: %s\n", error.what());
		return 1;
	}
}
