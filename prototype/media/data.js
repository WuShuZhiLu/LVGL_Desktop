/* ldesk media prototype — static media library. */
(() => {
  "use strict";

  const photos = [
    {
      id: "tide",
      name: "tide.jpg",
      meta: "1600 × 960 · 273 KB",
      tone: "#123b52",
      tone2: "#2b7a8c",
      badge: "JPG",
    },
    {
      id: "blue-rose",
      name: "blue-rose.jpg",
      meta: "1600 × 960 · 390 KB",
      tone: "#142b58",
      tone2: "#6d4fb8",
      badge: "JPG",
    },
    {
      id: "clay",
      name: "clay.jpg",
      meta: "1600 × 960 · 185 KB",
      tone: "#6b3b2a",
      tone2: "#c8845e",
      badge: "JPG",
    },
    {
      id: "moss",
      name: "moss.jpg",
      meta: "1600 × 960 · 241 KB",
      tone: "#1d3a2a",
      tone2: "#6f9a5e",
      badge: "JPG",
    },
    {
      id: "harbor",
      name: "harbor.jpg",
      meta: "1600 × 960 · 312 KB",
      tone: "#26364d",
      tone2: "#758ca8",
      badge: "JPG",
    },
    {
      id: "night",
      name: "night.jpg",
      meta: "1600 × 960 · 208 KB",
      tone: "#1a1830",
      tone2: "#4b3f7a",
      badge: "JPG",
    },
  ];

  const music = [
    {
      id: "summer",
      name: "summer.flac",
      meta: "FLAC · 3:42 · 28 MB",
      artist: "LDESK Sessions",
      tone: "#5b3fd4",
      tone2: "#d946ef",
      elapsed: "0:42",
      duration: "3:42",
      progress: 0.28,
    },
    {
      id: "night-flight",
      name: "夜航.mp3",
      meta: "MP3 · 4:08 · 9.6 MB",
      artist: "Northbound",
      tone: "#123b52",
      tone2: "#2b7a8c",
      elapsed: "0:00",
      duration: "4:08",
      progress: 0,
    },
    {
      id: "paper-moon",
      name: "paper-moon.flac",
      meta: "FLAC · 2:56 · 21 MB",
      artist: "Mira Chen",
      tone: "#6b3b2a",
      tone2: "#c8845e",
      elapsed: "0:00",
      duration: "2:56",
      progress: 0,
    },
    {
      id: "low-tide",
      name: "low-tide.m4a",
      meta: "M4A · 5:12 · 12 MB",
      artist: "LDESK Sessions",
      tone: "#1d3a2a",
      tone2: "#6f9a5e",
      elapsed: "0:00",
      duration: "5:12",
      progress: 0,
    },
  ];

  const videos = [
    {
      id: "tide-video",
      name: "tide.mp4",
      meta: "MP4 · 1080p · 24 MB",
      duration: "0:42",
      tone: "#123b52",
      tone2: "#2b7a8c",
    },
    {
      id: "harbor-video",
      name: "harbor.mp4",
      meta: "MP4 · 1080p · 38 MB",
      duration: "1:06",
      tone: "#26364d",
      tone2: "#758ca8",
    },
    {
      id: "night-video",
      name: "night.mp4",
      meta: "MP4 · 720p · 16 MB",
      duration: "0:58",
      tone: "#1a1830",
      tone2: "#4b3f7a",
    },
  ];

  window.MEDIA_DATA = { photos, music, videos };
})();
