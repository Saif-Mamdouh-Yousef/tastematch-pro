const express = require('express');
const router = express.Router();
const Database = require('better-sqlite3');
const path = require('path');

const db = new Database(process.env.DB_PATH || path.join(__dirname, '../db/tastematch.db'));

// List all restaurants or search by name/category
router.get('/', (req, res) => {
    const { search, category } = req.query;
    let query = 'SELECT * FROM restaurants';
    const params = [];

    if (search || category) {
        query += ' WHERE';
        if (search) {
            query += ' name LIKE ?';
            params.push(`%${search}%`);
        }
        if (category) {
            if (search) query += ' AND';
            query += ' category = ?';
            params.push(category);
        }
    }

    try {
        const restaurants = db.prepare(query).all(...params);
        res.json(restaurants);
    } catch (error) {
        res.status(500).json({ error: 'Failed to fetch restaurants' });
    }
});

// Get a single restaurant by ID
router.get('/:id', (req, res) => {
    try {
        const restaurant = db.prepare('SELECT * FROM restaurants WHERE id = ?').get(req.params.id);
        if (!restaurant) {
            return res.status(404).json({ error: 'Restaurant not found' });
        }
        res.json(restaurant);
    } catch (error) {
        res.status(500).json({ error: 'Failed to fetch restaurant' });
    }
});

module.exports = router;
