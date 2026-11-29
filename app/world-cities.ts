import { distance, type Point } from './planner';

// Major world cities the planner knows by name: centre point, IANA time zone and a
// few well-known areas to suggest for area preferences. Any other city still works
// through geocoding; this registry only removes guesswork for the common ones.
export type WorldCity = Point & {
  name: string;          // Name sent to the map services (English/local).
  label: string;         // Swedish display name.
  country: string;       // Swedish country name.
  timeZone: string;
  aliases: string[];
  areas: string[];
};

const city = (name: string, label: string, country: string, lat: number, lon: number, timeZone: string, areas: string[] = [], aliases: string[] = []): WorldCity =>
  ({ name, label, country, lat, lon, timeZone, areas, aliases });

export const worldCities: WorldCity[] = [
  // Norden
  city('Stockholm', 'Stockholm', 'Sverige', 59.3293, 18.0686, 'Europe/Stockholm', ['Gamla stan', 'Södermalm', 'Östermalm', 'Vasastan', 'Djurgården', 'Kungsholmen']),
  city('Gothenburg', 'Göteborg', 'Sverige', 57.7089, 11.9746, 'Europe/Stockholm', ['Haga', 'Linné', 'Majorna', 'Inom Vallgraven', 'Eriksberg'], ['göteborg', 'goteborg']),
  city('Malmö', 'Malmö', 'Sverige', 55.605, 13.0038, 'Europe/Stockholm', ['Gamla staden', 'Möllevången', 'Västra Hamnen', 'Davidshall'], ['malmo']),
  city('Copenhagen', 'Köpenhamn', 'Danmark', 55.6761, 12.5683, 'Europe/Copenhagen', ['Indre By', 'Nørrebro', 'Vesterbro', 'Christianshavn', 'Østerbro', 'Nyhavn'], ['köpenhamn', 'kobenhavn', 'københavn']),
  city('Oslo', 'Oslo', 'Norge', 59.9139, 10.7522, 'Europe/Oslo', ['Grünerløkka', 'Frogner', 'Aker Brygge', 'Bjørvika', 'Gamle Oslo']),
  city('Helsinki', 'Helsingfors', 'Finland', 60.1699, 24.9384, 'Europe/Helsinki', ['Kallio', 'Punavuori', 'Kamppi', 'Kruununhaka', 'Eira'], ['helsingfors']),
  city('Reykjavik', 'Reykjavik', 'Island', 64.1466, -21.9426, 'Atlantic/Reykjavik', ['Miðborg', 'Vesturbær', 'Laugavegur'], ['reykjavík']),
  // Västeuropa
  city('London', 'London', 'Storbritannien', 51.5074, -0.1278, 'Europe/London', ['Soho', 'Shoreditch', 'Covent Garden', 'South Bank', 'Camden', 'Notting Hill', 'Westminster']),
  city('Edinburgh', 'Edinburgh', 'Storbritannien', 55.9533, -3.1883, 'Europe/London', ['Old Town', 'New Town', 'Leith', 'Stockbridge']),
  city('Manchester', 'Manchester', 'Storbritannien', 53.4808, -2.2426, 'Europe/London', ['Northern Quarter', 'Ancoats', 'Spinningfields', 'Deansgate']),
  city('Dublin', 'Dublin', 'Irland', 53.3498, -6.2603, 'Europe/Dublin', ['Temple Bar', 'Grafton Street', 'Portobello', 'Smithfield']),
  city('Paris', 'Paris', 'Frankrike', 48.8566, 2.3522, 'Europe/Paris', ['Le Marais', 'Montmartre', 'Saint-Germain-des-Prés', 'Quartier Latin', 'Canal Saint-Martin', 'Pigalle']),
  city('Lyon', 'Lyon', 'Frankrike', 45.764, 4.8357, 'Europe/Paris', ['Vieux Lyon', 'Presqu\'île', 'Croix-Rousse', 'Confluence']),
  city('Marseille', 'Marseille', 'Frankrike', 43.2965, 5.3698, 'Europe/Paris', ['Vieux-Port', 'Le Panier', 'Cours Julien', 'Noailles']),
  city('Nice', 'Nice', 'Frankrike', 43.7102, 7.262, 'Europe/Paris', ['Vieux Nice', 'Promenade des Anglais', 'Port', 'Cimiez']),
  city('Brussels', 'Bryssel', 'Belgien', 50.8503, 4.3517, 'Europe/Brussels', ['Grand-Place', 'Sablon', 'Ixelles', 'Saint-Gilles', 'Marolles'], ['bryssel', 'bruxelles', 'brussel']),
  city('Antwerp', 'Antwerpen', 'Belgien', 51.2194, 4.4025, 'Europe/Brussels', ['Historisch Centrum', 'Zuid', 'Eilandje', 'Zurenborg'], ['antwerpen']),
  city('Amsterdam', 'Amsterdam', 'Nederländerna', 52.3676, 4.9041, 'Europe/Amsterdam', ['Jordaan', 'De Pijp', 'Grachtengordel', 'Oud-West', 'Noord', 'Oost']),
  city('Rotterdam', 'Rotterdam', 'Nederländerna', 51.9244, 4.4777, 'Europe/Amsterdam', ['Centrum', 'Kop van Zuid', 'Witte de Withkwartier', 'Delfshaven']),
  city('Berlin', 'Berlin', 'Tyskland', 52.52, 13.405, 'Europe/Berlin', ['Mitte', 'Kreuzberg', 'Prenzlauer Berg', 'Friedrichshain', 'Neukölln', 'Charlottenburg']),
  city('Hamburg', 'Hamburg', 'Tyskland', 53.5511, 9.9937, 'Europe/Berlin', ['St. Pauli', 'Sternschanze', 'HafenCity', 'Altona', 'Speicherstadt']),
  city('Munich', 'München', 'Tyskland', 48.1351, 11.582, 'Europe/Berlin', ['Altstadt', 'Maxvorstadt', 'Schwabing', 'Glockenbachviertel', 'Haidhausen'], ['münchen', 'munchen']),
  city('Frankfurt', 'Frankfurt', 'Tyskland', 50.1109, 8.6821, 'Europe/Berlin', ['Altstadt', 'Sachsenhausen', 'Bornheim', 'Nordend'], ['frankfurt am main']),
  city('Cologne', 'Köln', 'Tyskland', 50.9375, 6.9603, 'Europe/Berlin', ['Altstadt', 'Belgisches Viertel', 'Ehrenfeld', 'Südstadt'], ['köln', 'koln']),
  city('Zurich', 'Zürich', 'Schweiz', 47.3769, 8.5417, 'Europe/Zurich', ['Altstadt', 'Kreis 4', 'Zürich-West', 'Seefeld'], ['zürich']),
  city('Geneva', 'Genève', 'Schweiz', 46.2044, 6.1432, 'Europe/Zurich', ['Vieille Ville', 'Pâquis', 'Carouge', 'Plainpalais'], ['genève', 'genf']),
  city('Vienna', 'Wien', 'Österrike', 48.2082, 16.3738, 'Europe/Vienna', ['Innere Stadt', 'Neubau', 'Leopoldstadt', 'MuseumsQuartier', 'Naschmarkt'], ['wien']),
  city('Prague', 'Prag', 'Tjeckien', 50.0755, 14.4378, 'Europe/Prague', ['Staré Město', 'Malá Strana', 'Vinohrady', 'Žižkov', 'Holešovice'], ['prag', 'praha']),
  city('Budapest', 'Budapest', 'Ungern', 47.4979, 19.0402, 'Europe/Budapest', ['Belváros', 'Erzsébetváros', 'Budavári', 'Újlipótváros']),
  city('Warsaw', 'Warszawa', 'Polen', 52.2297, 21.0122, 'Europe/Warsaw', ['Stare Miasto', 'Śródmieście', 'Praga', 'Powiśle'], ['warszawa', 'warschau']),
  city('Krakow', 'Kraków', 'Polen', 50.0647, 19.945, 'Europe/Warsaw', ['Stare Miasto', 'Kazimierz', 'Podgórze'], ['kraków', 'krakau']),
  city('Tallinn', 'Tallinn', 'Estland', 59.437, 24.7536, 'Europe/Tallinn', ['Vanalinn', 'Kalamaja', 'Telliskivi', 'Rotermann']),
  city('Riga', 'Riga', 'Lettland', 56.9496, 24.1052, 'Europe/Riga', ['Vecrīga', 'Centrs', 'Āgenskalns']),
  city('Vilnius', 'Vilnius', 'Litauen', 54.6872, 25.2797, 'Europe/Vilnius', ['Senamiestis', 'Užupis', 'Naujamiestis']),
  // Södra Europa
  city('Madrid', 'Madrid', 'Spanien', 40.4168, -3.7038, 'Europe/Madrid', ['Sol', 'Malasaña', 'La Latina', 'Chueca', 'Lavapiés', 'Salamanca']),
  city('Barcelona', 'Barcelona', 'Spanien', 41.3874, 2.1686, 'Europe/Madrid', ['Barri Gòtic', 'El Born', 'Gràcia', 'Eixample', 'El Raval', 'Barceloneta']),
  city('Seville', 'Sevilla', 'Spanien', 37.3891, -5.9845, 'Europe/Madrid', ['Santa Cruz', 'Triana', 'Alameda', 'Arenal'], ['sevilla']),
  city('Valencia', 'Valencia', 'Spanien', 39.4699, -0.3763, 'Europe/Madrid', ['Ciutat Vella', 'Ruzafa', 'El Carmen', 'El Cabanyal']),
  city('Malaga', 'Málaga', 'Spanien', 36.7213, -4.4214, 'Europe/Madrid', ['Centro Histórico', 'Soho', 'La Malagueta', 'El Palo'], ['málaga']),
  city('Palma', 'Palma', 'Spanien', 39.5696, 2.6502, 'Europe/Madrid', ['Casco Antiguo', 'Santa Catalina', 'Portixol'], ['palma de mallorca']),
  city('Lisbon', 'Lissabon', 'Portugal', 38.7223, -9.1393, 'Europe/Lisbon', ['Alfama', 'Bairro Alto', 'Chiado', 'Baixa', 'Príncipe Real', 'Belém'], ['lissabon', 'lisboa']),
  city('Porto', 'Porto', 'Portugal', 41.1579, -8.6291, 'Europe/Lisbon', ['Ribeira', 'Baixa', 'Cedofeita', 'Foz do Douro']),
  city('Rome', 'Rom', 'Italien', 41.9028, 12.4964, 'Europe/Rome', ['Centro Storico', 'Trastevere', 'Monti', 'Testaccio', 'Prati'], ['rom', 'roma']),
  city('Milan', 'Milano', 'Italien', 45.4642, 9.19, 'Europe/Rome', ['Brera', 'Navigli', 'Duomo', 'Isola', 'Porta Venezia'], ['milano', 'milan']),
  city('Florence', 'Florens', 'Italien', 43.7696, 11.2558, 'Europe/Rome', ['Centro Storico', 'Oltrarno', 'Santa Croce', 'San Lorenzo'], ['florens', 'firenze']),
  city('Venice', 'Venedig', 'Italien', 45.4408, 12.3155, 'Europe/Rome', ['San Marco', 'Cannaregio', 'Dorsoduro', 'Castello'], ['venedig', 'venezia']),
  city('Naples', 'Neapel', 'Italien', 40.8518, 14.2681, 'Europe/Rome', ['Centro Storico', 'Chiaia', 'Quartieri Spagnoli', 'Vomero'], ['neapel', 'napoli']),
  city('Athens', 'Aten', 'Grekland', 37.9838, 23.7275, 'Europe/Athens', ['Plaka', 'Monastiraki', 'Psyrri', 'Koukaki', 'Kolonaki'], ['aten', 'athína']),
  city('Istanbul', 'Istanbul', 'Turkiet', 41.0082, 28.9784, 'Europe/Istanbul', ['Sultanahmet', 'Beyoğlu', 'Karaköy', 'Kadıköy', 'Beşiktaş', 'Balat']),
  city('Dubrovnik', 'Dubrovnik', 'Kroatien', 42.6507, 18.0944, 'Europe/Zagreb', ['Stari Grad', 'Ploče', 'Lapad']),
  city('Split', 'Split', 'Kroatien', 43.5081, 16.4402, 'Europe/Zagreb', ['Diokletianova palača', 'Varoš', 'Bačvice']),
  city('Belgrade', 'Belgrad', 'Serbien', 44.7866, 20.4489, 'Europe/Belgrade', ['Stari Grad', 'Dorćol', 'Savamala', 'Zemun'], ['belgrad', 'beograd']),
  city('Bucharest', 'Bukarest', 'Rumänien', 44.4268, 26.1025, 'Europe/Bucharest', ['Lipscani', 'Cotroceni', 'Floreasca'], ['bukarest', 'bucurești']),
  city('Sofia', 'Sofia', 'Bulgarien', 42.6977, 23.3219, 'Europe/Sofia', ['Centar', 'Lozenets', 'Oborishte']),
  // Nordamerika
  city('New York', 'New York', 'USA', 40.758, -73.9855, 'America/New_York', ['Manhattan', 'Brooklyn', 'Williamsburg', 'Harlem', 'SoHo', 'Lower East Side', 'Queens'], ['new york city', 'nyc']),
  city('Boston', 'Boston', 'USA', 42.3601, -71.0589, 'America/New_York', ['Back Bay', 'Beacon Hill', 'North End', 'Seaport', 'Cambridge']),
  city('Washington', 'Washington D.C.', 'USA', 38.9072, -77.0369, 'America/New_York', ['National Mall', 'Georgetown', 'Dupont Circle', 'U Street', 'Capitol Hill'], ['washington dc', 'washington d.c.', 'dc']),
  city('Philadelphia', 'Philadelphia', 'USA', 39.9526, -75.1652, 'America/New_York', ['Old City', 'Center City', 'Fishtown', 'South Philly']),
  city('Miami', 'Miami', 'USA', 25.7617, -80.1918, 'America/New_York', ['South Beach', 'Wynwood', 'Little Havana', 'Brickell', 'Design District']),
  city('Chicago', 'Chicago', 'USA', 41.8781, -87.6298, 'America/Chicago', ['The Loop', 'River North', 'Wicker Park', 'Lincoln Park', 'West Loop']),
  city('New Orleans', 'New Orleans', 'USA', 29.9511, -90.0715, 'America/Chicago', ['French Quarter', 'Marigny', 'Garden District', 'Bywater']),
  city('Austin', 'Austin', 'USA', 30.2672, -97.7431, 'America/Chicago', ['Downtown', 'South Congress', 'East Austin', 'Rainey Street']),
  city('Nashville', 'Nashville', 'USA', 36.1627, -86.7816, 'America/Chicago', ['Downtown', 'The Gulch', 'East Nashville', '12 South']),
  city('Denver', 'Denver', 'USA', 39.7392, -104.9903, 'America/Denver', ['LoDo', 'RiNo', 'Highlands', 'Cherry Creek']),
  city('Las Vegas', 'Las Vegas', 'USA', 36.1699, -115.1398, 'America/Los_Angeles', ['The Strip', 'Downtown', 'Arts District']),
  city('Los Angeles', 'Los Angeles', 'USA', 34.0522, -118.2437, 'America/Los_Angeles', ['Hollywood', 'Santa Monica', 'Venice', 'Silver Lake', 'Downtown', 'Beverly Hills'], ['la']),
  city('San Francisco', 'San Francisco', 'USA', 37.7749, -122.4194, 'America/Los_Angeles', ['Mission', 'North Beach', 'Hayes Valley', 'Chinatown', 'Castro', 'SoMa'], ['sf']),
  city('Seattle', 'Seattle', 'USA', 47.6062, -122.3321, 'America/Los_Angeles', ['Pike Place', 'Capitol Hill', 'Fremont', 'Ballard', 'Pioneer Square']),
  city('Honolulu', 'Honolulu', 'USA', 21.3069, -157.8583, 'Pacific/Honolulu', ['Waikiki', 'Chinatown', 'Kaka\'ako']),
  city('Toronto', 'Toronto', 'Kanada', 43.6532, -79.3832, 'America/Toronto', ['Kensington Market', 'Distillery District', 'Queen West', 'Yorkville', 'Leslieville']),
  city('Montreal', 'Montréal', 'Kanada', 45.5017, -73.5673, 'America/Toronto', ['Vieux-Montréal', 'Plateau-Mont-Royal', 'Mile End', 'Griffintown'], ['montréal']),
  city('Vancouver', 'Vancouver', 'Kanada', 49.2827, -123.1207, 'America/Vancouver', ['Gastown', 'Kitsilano', 'Yaletown', 'Mount Pleasant', 'Granville Island']),
  city('Mexico City', 'Mexico City', 'Mexiko', 19.4326, -99.1332, 'America/Mexico_City', ['Centro Histórico', 'Roma', 'Condesa', 'Coyoacán', 'Polanco'], ['ciudad de méxico', 'cdmx', 'mexico']),
  city('Havana', 'Havanna', 'Kuba', 23.1136, -82.3666, 'America/Havana', ['Habana Vieja', 'Vedado', 'Centro Habana'], ['havanna', 'la habana']),
  // Sydamerika
  city('Buenos Aires', 'Buenos Aires', 'Argentina', -34.6037, -58.3816, 'America/Argentina/Buenos_Aires', ['San Telmo', 'Palermo', 'Recoleta', 'La Boca', 'Puerto Madero']),
  city('Rio de Janeiro', 'Rio de Janeiro', 'Brasilien', -22.9068, -43.1729, 'America/Sao_Paulo', ['Copacabana', 'Ipanema', 'Santa Teresa', 'Lapa', 'Botafogo'], ['rio']),
  city('Sao Paulo', 'São Paulo', 'Brasilien', -23.5505, -46.6333, 'America/Sao_Paulo', ['Vila Madalena', 'Pinheiros', 'Jardins', 'Centro', 'Liberdade'], ['são paulo']),
  city('Lima', 'Lima', 'Peru', -12.0464, -77.0428, 'America/Lima', ['Miraflores', 'Barranco', 'Centro Histórico', 'San Isidro']),
  city('Bogota', 'Bogotá', 'Colombia', 4.5981, -74.0758, 'America/Bogota', ['La Candelaria', 'Chapinero', 'Zona G', 'Usaquén'], ['bogotá']),
  city('Medellin', 'Medellín', 'Colombia', 6.2442, -75.5812, 'America/Bogota', ['El Poblado', 'Laureles', 'Centro'], ['medellín']),
  city('Santiago', 'Santiago', 'Chile', -33.4489, -70.6693, 'America/Santiago', ['Lastarria', 'Bellavista', 'Providencia', 'Barrio Italia'], ['santiago de chile']),
  city('Cartagena', 'Cartagena', 'Colombia', 10.391, -75.4794, 'America/Bogota', ['Ciudad Amurallada', 'Getsemaní', 'Bocagrande']),
  // Afrika och Mellanöstern
  city('Marrakesh', 'Marrakech', 'Marocko', 31.6295, -7.9811, 'Africa/Casablanca', ['Medina', 'Gueliz', 'Hivernage', 'Kasbah'], ['marrakech']),
  city('Cairo', 'Kairo', 'Egypten', 30.0444, 31.2357, 'Africa/Cairo', ['Downtown', 'Zamalek', 'Islamic Cairo', 'Garden City'], ['kairo']),
  city('Cape Town', 'Kapstaden', 'Sydafrika', -33.9249, 18.4241, 'Africa/Johannesburg', ['City Bowl', 'V&A Waterfront', 'Bo-Kaap', 'Woodstock', 'Sea Point'], ['kapstaden']),
  city('Johannesburg', 'Johannesburg', 'Sydafrika', -26.2041, 28.0473, 'Africa/Johannesburg', ['Maboneng', 'Rosebank', 'Braamfontein', 'Melville']),
  city('Nairobi', 'Nairobi', 'Kenya', -1.2921, 36.8219, 'Africa/Nairobi', ['Westlands', 'Karen', 'Kilimani', 'CBD']),
  city('Lagos', 'Lagos', 'Nigeria', 6.4281, 3.4219, 'Africa/Lagos', ['Victoria Island', 'Ikoyi', 'Lekki']),
  city('Dubai', 'Dubai', 'Förenade Arabemiraten', 25.1972, 55.2744, 'Asia/Dubai', ['Downtown Dubai', 'Dubai Marina', 'Deira', 'Jumeirah', 'Al Fahidi']),
  city('Abu Dhabi', 'Abu Dhabi', 'Förenade Arabemiraten', 24.4539, 54.3773, 'Asia/Dubai', ['Corniche', 'Saadiyat', 'Al Maryah']),
  city('Doha', 'Doha', 'Qatar', 25.2854, 51.531, 'Asia/Qatar', ['Souq Waqif', 'West Bay', 'The Pearl', 'Msheireb']),
  city('Tel Aviv', 'Tel Aviv', 'Israel', 32.0853, 34.7818, 'Asia/Jerusalem', ['Jaffa', 'Neve Tzedek', 'Florentin', 'Rothschild']),
  city('Jerusalem', 'Jerusalem', 'Israel', 31.7683, 35.2137, 'Asia/Jerusalem', ['Gamla stan', 'Mahane Yehuda', 'German Colony']),
  city('Beirut', 'Beirut', 'Libanon', 33.8938, 35.5018, 'Asia/Beirut', ['Gemmayzeh', 'Mar Mikhael', 'Hamra', 'Downtown']),
  // Asien
  city('Tokyo', 'Tokyo', 'Japan', 35.6812, 139.7671, 'Asia/Tokyo', ['Shibuya', 'Shinjuku', 'Asakusa', 'Ginza', 'Harajuku', 'Shimokitazawa', 'Roppongi'], ['tokio', 'tōkyō']),
  city('Kyoto', 'Kyoto', 'Japan', 35.0116, 135.7681, 'Asia/Tokyo', ['Gion', 'Higashiyama', 'Arashiyama', 'Pontocho', 'Nishiki']),
  city('Osaka', 'Osaka', 'Japan', 34.6937, 135.5023, 'Asia/Tokyo', ['Namba', 'Dotonbori', 'Umeda', 'Shinsekai', 'Nakazakicho']),
  city('Seoul', 'Seoul', 'Sydkorea', 37.5665, 126.978, 'Asia/Seoul', ['Myeongdong', 'Hongdae', 'Gangnam', 'Insadong', 'Itaewon', 'Bukchon']),
  city('Busan', 'Busan', 'Sydkorea', 35.1796, 129.0756, 'Asia/Seoul', ['Haeundae', 'Nampo-dong', 'Gamcheon', 'Seomyeon']),
  city('Beijing', 'Peking', 'Kina', 39.9042, 116.4074, 'Asia/Shanghai', ['Dongcheng', 'Sanlitun', 'Houhai', 'Qianmen', '798 Art District'], ['peking', 'beijing']),
  city('Shanghai', 'Shanghai', 'Kina', 31.2304, 121.4737, 'Asia/Shanghai', ['The Bund', 'French Concession', 'Xintiandi', 'Jing\'an', 'Pudong']),
  city('Hong Kong', 'Hongkong', 'Kina', 22.282, 114.1588, 'Asia/Hong_Kong', ['Central', 'Sheung Wan', 'Tsim Sha Tsui', 'Mong Kok', 'Causeway Bay'], ['hongkong']),
  city('Taipei', 'Taipei', 'Taiwan', 25.033, 121.5654, 'Asia/Taipei', ['Ximending', 'Da\'an', 'Xinyi', 'Zhongshan']),
  city('Singapore', 'Singapore', 'Singapore', 1.2903, 103.852, 'Asia/Singapore', ['Marina Bay', 'Chinatown', 'Kampong Glam', 'Little India', 'Tiong Bahru', 'Orchard']),
  city('Bangkok', 'Bangkok', 'Thailand', 13.7563, 100.5018, 'Asia/Bangkok', ['Rattanakosin', 'Sukhumvit', 'Silom', 'Ari', 'Chinatown', 'Thonglor']),
  city('Chiang Mai', 'Chiang Mai', 'Thailand', 18.7883, 98.9853, 'Asia/Bangkok', ['Old City', 'Nimman', 'Riverside']),
  city('Kuala Lumpur', 'Kuala Lumpur', 'Malaysia', 3.139, 101.6869, 'Asia/Kuala_Lumpur', ['Bukit Bintang', 'KLCC', 'Chinatown', 'Bangsar']),
  city('Ho Chi Minh City', 'Ho Chi Minh-staden', 'Vietnam', 10.7769, 106.7009, 'Asia/Ho_Chi_Minh', ['District 1', 'District 3', 'Thao Dien'], ['saigon', 'ho chi minh']),
  city('Hanoi', 'Hanoi', 'Vietnam', 21.0285, 105.8542, 'Asia/Ho_Chi_Minh', ['Old Quarter', 'Hoan Kiem', 'Tay Ho', 'French Quarter']),
  city('Bali', 'Bali', 'Indonesien', -8.6705, 115.2126, 'Asia/Makassar', ['Ubud', 'Seminyak', 'Canggu', 'Sanur'], ['denpasar']),
  city('Jakarta', 'Jakarta', 'Indonesien', -6.2088, 106.8456, 'Asia/Jakarta', ['Kota Tua', 'Menteng', 'Kemang', 'Senopati']),
  city('Manila', 'Manila', 'Filippinerna', 14.5995, 120.9842, 'Asia/Manila', ['Intramuros', 'Makati', 'Bonifacio Global City', 'Binondo']),
  city('Mumbai', 'Mumbai', 'Indien', 18.94, 72.8353, 'Asia/Kolkata', ['Colaba', 'Fort', 'Bandra', 'Kala Ghoda', 'Lower Parel'], ['bombay']),
  city('Delhi', 'Delhi', 'Indien', 28.6139, 77.209, 'Asia/Kolkata', ['Connaught Place', 'Old Delhi', 'Hauz Khas', 'Khan Market'], ['new delhi']),
  city('Bangalore', 'Bangalore', 'Indien', 12.9716, 77.5946, 'Asia/Kolkata', ['Indiranagar', 'Koramangala', 'MG Road'], ['bengaluru']),
  city('Kathmandu', 'Katmandu', 'Nepal', 27.7172, 85.324, 'Asia/Kathmandu', ['Thamel', 'Durbar Square', 'Patan'], ['katmandu']),
  // Oceanien
  city('Sydney', 'Sydney', 'Australien', -33.8688, 151.2093, 'Australia/Sydney', ['The Rocks', 'Surry Hills', 'Newtown', 'Bondi', 'Darlinghurst', 'Circular Quay']),
  city('Melbourne', 'Melbourne', 'Australien', -37.8136, 144.9631, 'Australia/Melbourne', ['CBD', 'Fitzroy', 'Collingwood', 'St Kilda', 'South Yarra']),
  city('Brisbane', 'Brisbane', 'Australien', -27.4698, 153.0251, 'Australia/Brisbane', ['South Bank', 'Fortitude Valley', 'West End', 'New Farm']),
  city('Perth', 'Perth', 'Australien', -31.9505, 115.8605, 'Australia/Perth', ['Northbridge', 'Fremantle', 'Leederville', 'CBD']),
  city('Auckland', 'Auckland', 'Nya Zeeland', -36.8485, 174.7633, 'Pacific/Auckland', ['CBD', 'Ponsonby', 'Viaduct', 'Parnell']),
];

const normalize = (value: string) => value.toLowerCase().normalize('NFD').replace(/[̀-ͯ]/g, '').replace(/[.,]/g, '').replace(/\s+/g, ' ').trim();

/** Finds a known city by English, Swedish or local name, ignoring case and accents. */
export function findCity(input: string): WorldCity | undefined {
  const key = normalize(input.split(',')[0] || '');
  if (!key) return undefined;
  return worldCities.find((c) => [c.name, c.label, ...c.aliases].some((n) => normalize(n) === key));
}

/** The closest known city within maxKm, used to pick a time zone for unlisted places. */
export function nearestCity(point: Point, maxKm = 400): WorldCity | undefined {
  let best: WorldCity | undefined, bestKm = Infinity;
  for (const c of worldCities) { const km = distance(point, c); if (km < bestKm) { best = c; bestKm = km; } }
  return bestKm <= maxKm ? best : undefined;
}

export const popularCities = ['Stockholm', 'Paris', 'London', 'New York', 'Tokyo', 'Barcelona', 'Rome', 'Berlin', 'Lisbon', 'Bangkok'];
