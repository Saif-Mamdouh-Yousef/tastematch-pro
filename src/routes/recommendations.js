const express = require('express');
const router = express.Router();
const authenticateToken = require('../middleware/auth');
const Database = require('better-sqlite3');
const path = require('path');

const db = new Database(process.env.DB_PATH || path.join(__dirname, '../db/tastematch.db'));

router.get('/', authenticateToken, (req, res) => {
    try {
        // 1. Get user's top categories based on high ratings (4 or 5)
        const topCategories = db.prepare(`
            SELECT restaurants.category, COUNT(*) as count 
            FROM reviews 
            JOIN restaurants ON reviews.restaurant_id = restaurants.id 
            WHERE reviews.user_id = ? AND reviews.rating >= 4
            GROUP BY restaurants.category
            ORDER BY count DESC
            LIMIT 3
        `).all(req.user.id);

        if (topCategories.length === 0) {
            // If no data, return popular restaurants as fallback
            const popular = db.prepare(`
                SELECT restaurants.*, AVG(reviews.rating) as avg_rating 
                FROM restaurants 
                LEFT JOIN reviews ON restaurants.id = reviews.restaurant_id 
                GROUP BY restaurants.id 
                ORDER BY avg_rating DESC 
                LIMIT 5
            `).all();
            return res.json({ type: 'popular', recommendations: popular });
        }

        const categories = topCategories.map(c => c.category);
        
        // 2. Find restaurants in those categories not yet reviewed by the user
        const placeholders = categories.map(() => '?').join(',');
        const recommendations = db.prepare(`
            SELECT * FROM restaurants 
            WHERE category IN (${placeholders}) 
            AND id NOT IN (SELECT restaurant_id FROM reviews WHERE user_id = ?)
            LIMIT 5
        `).all(...categories, req.user.id);

        res.json({ type: 'personalized', recommendations });
    } catch (error) {
        res.status(500).json({ error: 'Failed to generate recommendations' });
    }
});

module.exports = router;
