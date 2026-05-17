const express = require('express');
const router = express.Router();
const authenticateToken = require('../middleware/auth');
const Database = require('better-sqlite3');
const path = require('path');

const db = new Database(process.env.DB_PATH || path.join(__dirname, '../db/tastematch.db'));

// Create a review
router.post('/', authenticateToken, (req, res) => {
    const { restaurant_id, rating, comment } = req.body;
    const user_id = req.user.id;

    if (!restaurant_id || !rating) {
        return res.status(400).json({ error: 'Restaurant ID and rating are required' });
    }

    try {
        const info = db.prepare('INSERT INTO reviews (user_id, restaurant_id, rating, comment) VALUES (?, ?, ?, ?)').run(user_id, restaurant_id, rating, comment);
        res.status(201).json({ message: 'Review submitted successfully', reviewId: info.lastInsertRowid });
    } catch (error) {
        res.status(500).json({ error: 'Failed to submit review' });
    }
});

// List reviews for a restaurant
router.get('/restaurant/:id', (req, res) => {
    try {
        const reviews = db.prepare(`
            SELECT reviews.*, users.username 
            FROM reviews 
            JOIN users ON reviews.user_id = users.id 
            WHERE restaurant_id = ? 
            ORDER BY created_at DESC
        `).all(req.params.id);
        res.json(reviews);
    } catch (error) {
        res.status(500).json({ error: 'Failed to fetch reviews' });
    }
});

// List reviews by a user
router.get('/user/:id', (req, res) => {
    try {
        const reviews = db.prepare(`
            SELECT reviews.*, restaurants.name as restaurant_name 
            FROM reviews 
            JOIN restaurants ON reviews.restaurant_id = restaurants.id 
            WHERE user_id = ? 
            ORDER BY created_at DESC
        `).all(req.params.id);
        res.json(reviews);
    } catch (error) {
        res.status(500).json({ error: 'Failed to fetch user reviews' });
    }
});

module.exports = router;
