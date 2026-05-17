const express = require('express');
const router = express.Router();
const authenticateToken = require('../middleware/auth');
const Database = require('better-sqlite3');
const path = require('path');

const db = new Database(process.env.DB_PATH || path.join(__dirname, '../db/tastematch.db'));

// Get own profile
router.get('/profile', authenticateToken, (req, res) => {
    try {
        const user = db.prepare('SELECT id, username, email, is_premium, created_at FROM users WHERE id = ?').get(req.user.id);
        res.json(user);
    } catch (error) {
        res.status(500).json({ error: 'Failed to fetch profile' });
    }
});

// Follow a user
router.post('/follow', authenticateToken, (req, res) => {
    const { following_id } = req.body;
    const follower_id = req.user.id;

    if (follower_id == following_id) {
        return res.status(400).json({ error: 'You cannot follow yourself' });
    }

    try {
        db.prepare('INSERT INTO follows (follower_id, following_id) VALUES (?, ?)').run(follower_id, following_id);
        res.status(201).json({ message: 'Followed successfully' });
    } catch (error) {
        if (error.code === 'SQLITE_CONSTRAINT') {
            return res.status(400).json({ error: 'Already following this user' });
        }
        res.status(500).json({ error: 'Failed to follow user' });
    }
});

// Get reviews from followed users (Social Feed)
router.get('/feed', authenticateToken, (req, res) => {
    try {
        const reviews = db.prepare(`
            SELECT reviews.*, users.username, restaurants.name as restaurant_name 
            FROM reviews 
            JOIN users ON reviews.user_id = users.id 
            JOIN restaurants ON reviews.restaurant_id = restaurants.id
            WHERE reviews.user_id IN (SELECT following_id FROM follows WHERE follower_id = ?)
            OR reviews.user_id = ?
            ORDER BY reviews.created_at DESC
        `).all(req.user.id, req.user.id);
        res.json(reviews);
    } catch (error) {
        res.status(500).json({ error: 'Failed to fetch feed' });
    }
});

module.exports = router;
