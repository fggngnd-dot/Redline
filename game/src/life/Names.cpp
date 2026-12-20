#include "Names.h"

#include "../Random.h"

#include <array>
#include <vector>

namespace sandbox::life {

namespace {

template <size_t N>
const char* pick(const std::array<const char*, N>& list, uint64_t seed)
{
    return list[size_t(seed % N)];
}

struct Pool {
    std::vector<const char*> surnames;
    std::vector<const char*> male;
    std::vector<const char*> female;
};

const Pool& pool(Heritage h)
{
    static const std::array<Pool, size_t(Heritage::Count)> pools = [] {
        std::array<Pool, size_t(Heritage::Count)> p;
        p[size_t(Heritage::Irish)] = {
            {"Doyle", "Byrne", "Gallagher", "Kavanagh", "Brennan", "Mulcahy", "Flanagan", "Hennessy", "Dunleavy",
             "Keane", "Sweeney", "Moriarty", "Quinlan", "Callahan", "Donnelly", "Fitzpatrick", "Tierney", "Rafferty"},
            {"Sean", "Patrick", "Liam", "Declan", "Brendan", "Kevin", "Dennis", "Colm", "Ciaran"},
            {"Siobhan", "Maeve", "Colleen", "Aoife", "Bridget", "Nora", "Kathleen", "Erin", "Sinead"}};
        p[size_t(Heritage::Polish)] = {
            {"Kowalczyk", "Nowicki", "Wisniewski", "Zielinski", "Szymanski", "Wojcik", "Kaminski", "Lewandowski",
             "Dabrowski", "Mazur", "Krawczyk", "Pawlak", "Sobczak", "Wrobel", "Jablonski", "Gorski", "Majewski"},
            {"Tomasz", "Piotr", "Krzysztof", "Marek", "Pawel", "Stanley", "Walter", "Kazimierz", "Jakub"},
            {"Agnieszka", "Katarzyna", "Dorota", "Halina", "Ewa", "Bozena", "Gosia", "Wanda", "Zofia"}};
        p[size_t(Heritage::Mexican)] = {
            {"Hernandez", "Ramirez", "Gutierrez", "Castillo", "Mendoza", "Delgado", "Herrera", "Salazar", "Ochoa",
             "Villanueva", "Zamora", "Cervantes", "Arellano", "Navarro", "Barajas", "Esquivel", "Ibarra", "Montoya"},
            {"Jose", "Luis", "Alejandro", "Miguel", "Jesus", "Javier", "Ramon", "Eduardo", "Rogelio", "Arturo"},
            {"Guadalupe", "Maria", "Veronica", "Alejandra", "Rosa", "Yesenia", "Marisol", "Leticia", "Paola"}};
        p[size_t(Heritage::BlackAmerican)] = {
            {"Washington", "Jefferson", "Banks", "Coleman", "Freeman", "Gaines", "Hollins", "Jenkins", "Merriweather",
             "Pettaway", "Simmons", "Tolliver", "Wardlaw", "Booker", "Dorsey", "Fountain", "Gillespie", "Hairston"},
            {"Darnell", "Andre", "Terrence", "Marcus", "Jamal", "Reginald", "Tyrell", "DeShawn", "Cedric", "Malik"},
            {"Keisha", "Tamika", "Latoya", "Imani", "Shanice", "Ebony", "Monique", "Aaliyah", "Danielle", "Tasha"}};
        p[size_t(Heritage::Italian)] = {
            {"Esposito", "Romano", "Lombardi", "Moretti", "Ricci", "Bianchi", "DeLuca", "Ferraro", "Gallo",
             "Marino", "Santoro", "Testa", "Caruso", "Bellini", "Pagano", "Orlando", "Messina", "Russo"},
            {"Anthony", "Vincent", "Salvatore", "Dominic", "Carmine", "Joseph", "Frank", "Nicholas", "Gino"},
            {"Angela", "Theresa", "Gina", "Rosalie", "Francesca", "Carla", "Lucia", "Donna", "Marisa"}};
        p[size_t(Heritage::Greek)] = {
            {"Papadopoulos", "Kostopoulos", "Georgiou", "Nikolaidis", "Karras", "Demos", "Vlahos", "Andreou",
             "Christakis", "Galanis", "Pappas", "Stavros", "Dimas", "Lekkas"},
            {"Nikos", "Georgios", "Dimitri", "Kostas", "Yiannis", "Spiro", "Gus", "Theo", "Andreas"},
            {"Eleni", "Katerina", "Despina", "Sophia", "Maria", "Vasiliki", "Georgia", "Anastasia", "Irini"}};
        p[size_t(Heritage::Korean)] = {
            {"Kim", "Park", "Choi", "Jung", "Kang", "Cho", "Yoon", "Jang", "Lim", "Han", "Shin", "Seo", "Kwon", "Hwang"},
            {"Min-jun", "Ji-ho", "Sung", "Daniel", "David", "Joon", "Hyun-woo", "Steve", "Paul"},
            {"Ji-yeon", "Soo-ah", "Grace", "Eunice", "Min-ji", "Hana", "Julie", "Seo-yeon", "Christine"}};
        p[size_t(Heritage::PuertoRican)] = {
            {"Rivera", "Colon", "Santiago", "Velazquez", "Rosario", "Figueroa", "Ortiz", "Pagan", "Quinones",
             "Matos", "Burgos", "Feliciano", "Acevedo", "Serrano"},
            {"Angel", "Hector", "Carlos", "Edwin", "Jorge", "Wilfredo", "Xavier", "Luis", "Nestor"},
            {"Carmen", "Nilda", "Iris", "Marisel", "Jasmine", "Yolanda", "Ivelisse", "Brenda", "Zoraida"}};
        p[size_t(Heritage::German)] = {
            {"Schmidt", "Hoffmann", "Becker", "Krueger", "Vogel", "Hartmann", "Brandt", "Schreiber", "Zimmerman",
             "Lindner", "Kessler", "Fuchs", "Weber", "Baumann", "Engel", "Sauer"},
            {"Karl", "Dieter", "Kurt", "Gary", "Eric", "Mark", "Henry", "Otto", "Fritz"},
            {"Gretchen", "Heidi", "Karen", "Linda", "Ingrid", "Ruth", "Susan", "Hilde", "Greta"}};
        p[size_t(Heritage::Ukrainian)] = {
            {"Kovalenko", "Shevchuk", "Bondarenko", "Tkachuk", "Melnyk", "Hrytsenko", "Lysenko", "Savchuk",
             "Kravets", "Moroz", "Petrenko", "Danyliuk"},
            {"Oleksandr", "Taras", "Bohdan", "Mykola", "Andriy", "Yuriy", "Ivan", "Roman", "Dmytro"},
            {"Oksana", "Olena", "Iryna", "Natalia", "Halyna", "Larysa", "Svitlana", "Tetiana", "Daryna"}};
        p[size_t(Heritage::Indian)] = {
            {"Patel", "Shah", "Desai", "Mehta", "Reddy", "Iyer", "Nair", "Chopra", "Kapoor", "Joshi", "Rao",
             "Banerjee", "Malhotra", "Trivedi"},
            {"Raj", "Arjun", "Vikram", "Sanjay", "Rohan", "Anil", "Nikhil", "Amit", "Dev"},
            {"Priya", "Anjali", "Neha", "Divya", "Sunita", "Kavya", "Meera", "Pooja", "Lakshmi"}};
        p[size_t(Heritage::Filipino)] = {
            {"Santos", "Reyes", "Cruz", "Bautista", "Mendoza", "Dela Cruz", "Villanueva", "Aquino", "Ramos",
             "Castro", "Manalo", "Pascual", "Soriano", "Tolentino"},
            {"Jun", "Rommel", "Arnel", "Marlon", "Paolo", "Jericho", "Ramil", "Noel", "Joel"},
            {"Maricel", "Rowena", "Jocelyn", "Analyn", "Lorna", "Kristine", "Divina", "Cherry", "Rhea"}};
        p[size_t(Heritage::Swedish)] = {
            {"Lindqvist", "Johansson", "Nordstrom", "Bergstrom", "Engstrom", "Lundgren", "Sandberg", "Holmquist",
             "Dahl", "Ekberg", "Forsberg", "Nyberg"},
            {"Lars", "Erik", "Nils", "Anders", "Sven", "Carl", "Gunnar", "Olof", "Per"},
            {"Ingrid", "Astrid", "Karin", "Britta", "Elsa", "Linnea", "Annika", "Signe", "Maja"}};
        p[size_t(Heritage::Lithuanian)] = {
            {"Kazlauskas", "Petrauskas", "Jankauskas", "Stankevicius", "Vasiliauskas", "Zukauskas", "Butkus",
             "Paulauskas", "Navickas", "Urbonas", "Grigas", "Mockus"},
            {"Jonas", "Vytautas", "Algirdas", "Darius", "Mindaugas", "Tomas", "Rimas", "Antanas", "Saulius"},
            {"Ruta", "Egle", "Daiva", "Jurga", "Aldona", "Birute", "Laima", "Vida", "Ausra"}};
        p[size_t(Heritage::Vietnamese)] = {
            {"Nguyen", "Tran", "Le", "Pham", "Huynh", "Vo", "Dang", "Bui", "Do", "Ho", "Ngo", "Duong", "Ly"},
            {"Minh", "Tuan", "Huy", "Long", "Thanh", "Bao", "Khoa", "Peter", "Kevin"},
            {"Lan", "Linh", "Mai", "Thu", "Hoa", "Ngoc", "Trang", "Vy", "Tammy"}};
        return p;
    }();
    return pools[size_t(h)];
}

// Everyday American first names by generation (anyone may carry one).
const std::array<const char*, 24> kOldMale{"Robert", "Richard", "Donald", "Ronald", "Gerald", "Harold", "Walter",
                                           "Eugene", "Raymond", "Earl", "Leonard", "Howard", "Norman", "Ralph",
                                           "Lloyd", "Clarence", "Vernon", "Herbert", "Melvin", "Floyd", "Wayne",
                                           "Roger", "Larry", "Dale"};
const std::array<const char*, 24> kOldFemale{"Barbara", "Dorothy", "Shirley", "Patricia", "Joan", "Judith", "Carol",
                                             "Beverly", "Marilyn", "Gloria", "Darlene", "Phyllis", "Lorraine",
                                             "Janet", "Doris", "Arlene", "Bonnie", "Peggy", "Joyce", "Delores",
                                             "Elaine", "Marlene", "Irene", "Rita"};
const std::array<const char*, 24> kMidMale{"Michael", "David", "James", "John", "Christopher", "Brian", "Jason",
                                           "Jeffrey", "Scott", "Steven", "Timothy", "Matthew", "Todd", "Shawn",
                                           "Derek", "Craig", "Troy", "Chad", "Travis", "Keith", "Eric", "Aaron",
                                           "Jeremy", "Greg"};
const std::array<const char*, 24> kMidFemale{"Jennifer", "Lisa", "Michelle", "Kimberly", "Amy", "Angela", "Melissa",
                                             "Stephanie", "Heather", "Nicole", "Tracy", "Dawn", "Rebecca", "Kelly",
                                             "Tiffany", "Christina", "Wendy", "Shannon", "Tara", "April", "Erica",
                                             "Monica", "Holly", "Jill"};
const std::array<const char*, 24> kYoungMale{"Tyler", "Austin", "Brandon", "Caleb", "Dylan", "Ethan", "Gavin",
                                             "Hunter", "Isaiah", "Jayden", "Logan", "Mason", "Noah", "Owen", "Ryan",
                                             "Wyatt", "Xavier", "Zach", "Cole", "Elijah", "Jordan", "Landon",
                                             "Nathan", "Cameron"};
const std::array<const char*, 24> kYoungFemale{"Ashley", "Brianna", "Chloe", "Destiny", "Emma", "Hailey", "Isabella",
                                               "Jasmine", "Kayla", "Madison", "Mackenzie", "Olivia", "Paige",
                                               "Sierra", "Taylor", "Zoe", "Avery", "Brooke", "Gabriella", "Lauren",
                                               "Morgan", "Riley", "Sydney", "Alyssa"};

} // namespace

const char* heritageName(Heritage h)
{
    static const char* names[] = {"Irish", "Polish", "Mexican", "Black American", "Italian", "Greek", "Korean",
                                  "Puerto Rican", "German", "Ukrainian", "Indian", "Filipino", "Swedish",
                                  "Lithuanian", "Vietnamese"};
    return names[size_t(h)];
}

std::string familyName(Heritage h, uint64_t familySeed)
{
    const auto& s = pool(h).surnames;
    return s[size_t(mixHash(familySeed, 0x5A11) % s.size())];
}

std::string firstName(Heritage h, bool female, int birthYear, uint64_t seed)
{
    Random rng(mixHash(seed, 0xF1257));
    // Most people born here carry a name of their generation; families keep their own names too.
    const float own = h == Heritage::BlackAmerican ? 0.45f : h == Heritage::Irish || h == Heritage::German ? 0.3f : 0.55f;
    if (rng.chance(own)) {
        const auto& p = pool(h);
        const auto& l = female ? p.female : p.male;
        return l[size_t(rng.next() % l.size())];
    }
    const uint64_t r = rng.next();
    if (birthYear < 1962)
        return female ? pick(kOldFemale, r) : pick(kOldMale, r);
    if (birthYear < 1992)
        return female ? pick(kMidFemale, r) : pick(kMidMale, r);
    return female ? pick(kYoungFemale, r) : pick(kYoungMale, r);
}

std::string nickname(uint64_t seed, bool female)
{
    Random rng(mixHash(seed, 0x91C4));
    if (!rng.chance(0.07f))
        return {};
    static const std::array<const char*, 16> men{"Big Mike", "Lefty", "Junior", "Tiny", "Smitty", "Red", "Sarge",
                                                 "Doc", "Slim", "Boots", "Ace", "Moose", "Sully", "Bones", "Cheech",
                                                 "Professor"};
    static const std::array<const char*, 10> women{"Red", "Peaches", "Boots", "Doc", "Sunny", "Lucky", "Tiny",
                                                   "Coco", "Birdie", "Sarge"};
    return female ? pick(women, rng.next()) : pick(men, rng.next());
}

} // namespace sandbox::life
