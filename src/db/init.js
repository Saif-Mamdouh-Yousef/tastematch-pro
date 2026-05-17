const Database = require('better-sqlite3');
const path = require('path');
const fs = require('fs');

const dbPath = path.resolve(__dirname, 'tastematch.db');
const schemaPath = path.resolve(__dirname, 'schema.sql');

const db = new Database(dbPath);

const schema = fs.readFileSync(schemaPath, 'utf8');
db.exec(schema);

console.log('Database schema created.');

// Seeding initial restaurants
const insertRestaurant = db.prepare('INSERT INTO restaurants (name, category, location) VALUES (?, ?, ?)');

const initialRestaurants = [
    ['Spicy Thai', 'Thai', 'Downtown'],
    ['Burger Heaven', 'American', 'Midtown'],
    ['Sushi Zen', 'Japanese', 'Uptown'],
    ['Pasta Palace', 'Italian', 'Little Italy'],
    ['Taco Fiesta', 'Mexican', 'East Side']
];

const checkRestaurants = db.prepare('SELECT COUNT(*) as count FROM restaurants').get();

if (checkRestaurants.count === 0) {
    initialRestaurants.forEach(restaurant => {
        insertRestaurant.run(restaurant);
    });
    console.log('Initial restaurants seeded.');
} else {
    console.log('Restaurants already exist, skipping seeding.');
}

db.close();
